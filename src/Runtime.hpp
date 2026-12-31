#pragma once

#include <Geode/Geode.hpp>
#include <subbot/core/FrameStepper.hpp>
#include <subbot/core/Substep.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace subbot {

struct MacroEvent {
    std::uint64_t tick = 0;
    int button = 1;
    bool player2 = false;
    bool down = false;
};

struct Runtime {
    std::uint64_t requestedSubFps = 240;
    bool cbfEnabled = true;
    bool trajectoryEnabled = true;
    bool recording = false;
    bool playing = false;
    bool paused = false;
    bool injecting = false;
    std::uint32_t stepTokens = 0;

    std::uint64_t recordStartStep = 0;
    std::uint64_t playbackStartStep = 0;
    std::uint64_t playbackStopStep = std::numeric_limits<std::uint64_t>::max();
    std::size_t playbackIndex = 0;
    std::vector<MacroEvent> macro;

    core::FrameSubstep displayedCursor{};
    std::uint64_t executedSubsteps = 0;
    bool rateCapped = false;
};

inline Runtime& state() {
    static Runtime value;
    return value;
}

inline constexpr std::uint32_t kMaxPlayerSubstepsPerTick = 32;
inline constexpr std::uint64_t kBasePhysicsRate = 240;

// The setting accepts all non-zero uint64 values. Runtime execution is bounded
// independently to prevent a user-entered maximum value from freezing Android.
inline std::uint32_t substepsPerPhysicsTick() {
    const auto rate = state().requestedSubFps;
    const auto quotient = rate / kBasePhysicsRate;
    const auto rounded = quotient + static_cast<std::uint64_t>(rate % kBasePhysicsRate != 0);
    const auto result = std::max<std::uint64_t>(1, rounded);
    state().rateCapped = result > kMaxPlayerSubstepsPerTick;
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(result, kMaxPlayerSubstepsPerTick));
}

inline void loadSettings() {
    auto* mod = geode::Mod::get();
    auto& s = state();

    const auto savedRate = mod->getSavedValue<std::string>("subfps", "240");
    std::uint64_t parsed = 240;
    if (core::parseSubFps(savedRate, parsed)) {
        s.requestedSubFps = parsed;
    }

    s.cbfEnabled = mod->getSavedValue<bool>("cbf-enabled", true);
    s.trajectoryEnabled = mod->getSavedValue<bool>("trajectory-enabled", true);

    const auto savedMacro = mod->getSavedValue<std::string>("macro-data", "");
    s.macro.clear();

    std::size_t start = 0;
    while (start < savedMacro.size()) {
        const auto end = savedMacro.find('\n', start);
        const auto lineEnd = end == std::string::npos ? savedMacro.size() : end;
        const auto line = std::string_view(savedMacro).substr(start, lineEnd - start);

        std::uint64_t tick = 0;
        int button = 1;
        unsigned player2 = 0;
        unsigned down = 0;

        const auto first = line.find(',');
        const auto second = first == std::string_view::npos ? first : line.find(',', first + 1);
        const auto third = second == std::string_view::npos ? second : line.find(',', second + 1);

        bool valid = first != std::string_view::npos &&
            second != std::string_view::npos &&
            third != std::string_view::npos;

        if (valid) {
            const auto a = std::from_chars(line.data(), line.data() + first, tick);
            const auto b = std::from_chars(line.data() + first + 1, line.data() + second, button);
            const auto c = std::from_chars(line.data() + second + 1, line.data() + third, player2);
            const auto d = std::from_chars(line.data() + third + 1, line.data() + line.size(), down);
            valid = a.ec == std::errc{} && b.ec == std::errc{} &&
                c.ec == std::errc{} && d.ec == std::errc{} &&
                a.ptr == line.data() + first &&
                b.ptr == line.data() + second &&
                c.ptr == line.data() + third &&
                d.ptr == line.data() + line.size() &&
                (button == 1 || button == 2 || button == 3) &&
                player2 <= 1 && down <= 1;
        }

        if (valid && s.macro.size() < 500000) {
            s.macro.push_back(MacroEvent{tick, button, player2 != 0, down != 0});
        }

        start = lineEnd + 1;
    }
}

inline void saveSettings() {
    auto* mod = geode::Mod::get();
    auto& s = state();

    mod->setSavedValue("subfps", std::to_string(s.requestedSubFps));
    mod->setSavedValue("cbf-enabled", s.cbfEnabled);
    mod->setSavedValue("trajectory-enabled", s.trajectoryEnabled);
}

inline void saveMacro() {
    std::string serialized;
    serialized.reserve(state().macro.size() * 24);

    for (const auto& event : state().macro) {
        serialized += std::to_string(event.tick);
        serialized += ',';
        serialized += std::to_string(event.button);
        serialized += ',';
        serialized += event.player2 ? "1," : "0,";
        serialized += event.down ? "1\n" : "0\n";
    }

    geode::Mod::get()->setSavedValue("macro-data", serialized);
}

inline void startRecording(std::uint64_t currentStep) {
    auto& s = state();
    s.macro.clear();
    s.recordStartStep = currentStep;
    s.recording = true;
    s.playing = false;
    s.playbackIndex = 0;
}

inline void stopRecording() {
    auto& s = state();
    s.recording = false;
    saveMacro();
}

inline void startPlayback(std::uint64_t currentStep) {
    auto& s = state();
    s.recording = false;
    if (s.macro.empty()) {
        loadSettings();
    }
    s.playbackStartStep = currentStep;
    s.playbackStopStep = std::numeric_limits<std::uint64_t>::max();
    s.playbackIndex = 0;
    s.playing = !s.macro.empty();
    s.paused = false;
    s.stepTokens = 0;
}

inline std::uint64_t relativeStep(int currentStep, std::uint64_t startStep) {
    if (currentStep < 0) return 0;
    const auto step = static_cast<std::uint64_t>(currentStep);
    return step >= startStep ? step - startStep : 0;
}

} // namespace subbot
