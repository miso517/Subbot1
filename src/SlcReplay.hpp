#pragma once

#include "Runtime.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

namespace subbot::slc {

// SLC3's public ActionAtom wire format. This intentionally emits the simplest
// valid form (one Input section per action); readers can consume it alongside
// compressed Input/Repeat sections produced by other SLC implementations.
template <class T>
inline void appendLE(std::string& out, T value) {
    static_assert(std::is_integral_v<T>);
    using U = std::make_unsigned_t<T>;
    const auto bits = static_cast<U>(value);
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        out.push_back(static_cast<char>((bits >> (i * 8)) & static_cast<U>(0xff)));
    }
}

inline bool encodeV3(
    const std::vector<MacroEvent>& events,
    std::uint64_t subdivisionsPerPhysicsTick,
    std::string& output,
    std::string& error
) {
    if (subdivisionsPerPhysicsTick == 0) {
        error = "Invalid Sub-FPS subdivision count.";
        return false;
    }

    struct Action {
        std::uint64_t frame;
        int button;
        bool player2;
        bool holding;
    };

    std::vector<Action> actions;
    actions.reserve(events.size());
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();

    for (const auto& event : events) {
        if (event.button < 1 || event.button > 3 ||
            event.fraction < 0.0 || event.fraction > 1.0) {
            continue;
        }
        if (event.tick > max / subdivisionsPerPhysicsTick) {
            error = "Macro is too long for the SLC3 frame counter.";
            return false;
        }

        const auto base = event.tick * subdivisionsPerPhysicsTick;
        const auto offset = static_cast<std::uint64_t>(
            event.fraction * static_cast<double>(subdivisionsPerPhysicsTick) + 0.5
        );
        if (offset > max - base) {
            error = "Macro is too long for the SLC3 frame counter.";
            return false;
        }
        actions.push_back({base + offset, event.button, event.player2, event.down});
    }

    // SLC actions are delta encoded and must be in chronological order.
    std::stable_sort(actions.begin(), actions.end(),
        [](const Action& a, const Action& b) { return a.frame < b.frame; });

    std::string actionPayload;
    appendLE<std::uint64_t>(actionPayload, static_cast<std::uint64_t>(actions.size()));
    std::uint64_t previousFrame = 0;

    for (const auto& action : actions) {
        if (action.frame < previousFrame) {
            error = "Macro actions are not in chronological order.";
            return false;
        }
        const auto delta = action.frame - previousFrame;

        // Four low bits in the packed state are used by button/player/hold.
        // The largest representable SLC3 delta is therefore 2^60 - 1.
        std::uint8_t deltaSize = 0;
        if (delta < (std::uint64_t{1} << 4)) {
            deltaSize = 0; // 1 byte
        } else if (delta < (std::uint64_t{1} << 12)) {
            deltaSize = 1; // 2 bytes
        } else if (delta < (std::uint64_t{1} << 28)) {
            deltaSize = 2; // 4 bytes
        } else if (delta < (std::uint64_t{1} << 60)) {
            deltaSize = 3; // 8 bytes
        } else {
            error = "An action gap exceeds the SLC3 64-bit delta limit.";
            return false;
        }

        // Input section header: id=Input (00), delta-width exponent, count=1.
        appendLE<std::uint16_t>(actionPayload,
            static_cast<std::uint16_t>(deltaSize << 12));

        const std::uint64_t state =
            (delta << 4) |
            (static_cast<std::uint64_t>(action.button) << 2) |
            (static_cast<std::uint64_t>(action.player2) << 1) |
            static_cast<std::uint64_t>(action.holding);

        const std::size_t stateBytes = std::size_t{1} << deltaSize;
        for (std::size_t i = 0; i < stateBytes; ++i) {
            actionPayload.push_back(static_cast<char>((state >> (i * 8)) & 0xff));
        }
        previousFrame = action.frame;
    }

    // SLC3RPLY header, 64-byte metadata block, one ActionAtom, footer 0xCC.
    output.clear();
    output.reserve(8 + 2 + 64 + 12 + actionPayload.size() + 1);
    output.append("SLC3RPLY", 8);
    appendLE<std::uint16_t>(output, 64);

    const double tps = 240.0 * static_cast<double>(subdivisionsPerPhysicsTick);
    const auto tpsBits = [&] {
        std::uint64_t bits = 0;
        static_assert(sizeof(bits) == sizeof(tps));
        std::memcpy(&bits, &tps, sizeof(bits));
        return bits;
    }();
    appendLE<std::uint64_t>(output, tpsBits); // metadata TPS
    appendLE<std::uint64_t>(output, 0);       // seed
    appendLE<std::uint32_t>(output, 2);      // metadata version
    appendLE<std::uint32_t>(output, 22091);  // Geometry Dash 2.2091 build
    appendLE<std::uint32_t>(output, 0);      // randomness algorithm
    output.append(36, '\0');                 // reserved metadata padding

    appendLE<std::uint32_t>(output, 1); // AtomId::Action
    appendLE<std::uint64_t>(output, static_cast<std::uint64_t>(actionPayload.size()));
    output.append(actionPayload);
    output.push_back(static_cast<char>(0xCC));
    return true;
}

inline bool saveV3ToModFolder(
    const std::vector<MacroEvent>& events,
    std::uint64_t subdivisionsPerPhysicsTick,
    std::string* savedPath = nullptr,
    std::string* errorOut = nullptr
) {
    std::string bytes;
    std::string error;
    if (!encodeV3(events, subdivisionsPerPhysicsTick, bytes, error)) {
        if (errorOut) *errorOut = error;
        return false;
    }

    const auto path = geode::Mod::get()->getSaveDir() / "Subbot1.slc";
    auto result = geode::utils::file::writeString(path, bytes);
    if (!result) {
        if (errorOut) *errorOut = result.unwrapErr().toString();
        return false;
    }
    if (savedPath) *savedPath = path.string();
    return true;
}

} // namespace subbot::slc
