#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>
#include <system_error>

namespace subbot::core {

inline constexpr std::uint64_t kMaxSubFps = std::numeric_limits<std::uint64_t>::max();
inline constexpr std::uint32_t kDefaultMaxExecutedSubstepsPerFrame = 4096;

struct SubstepPlan {
    std::uint64_t requestedSubsteps = 0;
    std::uint32_t executedSubsteps = 0;
    double deltaPerSubstep = 0.0;
    bool capped = false;
    bool valid = false;
};

// Parses an unsigned decimal value without passing through floating point.
// Zero is rejected because a frame cannot be divided into zero substeps.
[[nodiscard]] inline bool parseSubFps(std::string_view text, std::uint64_t& value) noexcept {
    if (text.empty()) {
        return false;
    }

    std::uint64_t parsed = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed, 10);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || parsed == 0) {
        return false;
    }

    value = parsed;
    return true;
}

// Compute the exact player/world delta for one manual subdivision of a
// 240 Hz physics tick. This value must bypass GJBaseGameLayer::getModifiedDelta,
// which rounds deltas back to vanilla 1/240-second quanta.
[[nodiscard]] inline double manualSubstepDelta(
    double timewarp,
    std::uint64_t subdivisionsPerTick
) noexcept {
    if (!std::isfinite(timewarp) || subdivisionsPerTick == 0) {
        return 0.0;
    }

    const double clampedWarp = std::clamp(timewarp, 0.0001, 1.0);
    return clampedWarp /
        (240.0 * static_cast<double>(subdivisionsPerTick));
}

// Manual stepping already knows the exact delta supplied to the game. Prefer
// it over subtracting large monotonic timestamps, where very small 64-bit-rate
// substeps can be rounded to zero by floating-point precision.
[[nodiscard]] inline double resolveFrameDelta(
    double wallClockDelta,
    double exactSimulationDelta,
    bool explicitAdvance
) noexcept {
    if (explicitAdvance && std::isfinite(exactSimulationDelta) &&
        exactSimulationDelta > 0.0) {
        return exactSimulationDelta;
    }
    return std::isfinite(wallClockDelta) && wallClockDelta > 0.0
        ? wallClockDelta
        : 0.0;
}

// The requested value may be as large as UINT64_MAX, but actual per-frame work
// is always limited by maxExecutedSubsteps. This prevents accidental hangs.
[[nodiscard]] inline SubstepPlan makeSubstepPlan(
    double frameDelta,
    std::uint64_t requestedSubsteps,
    std::uint32_t maxExecutedSubsteps = kDefaultMaxExecutedSubstepsPerFrame
) noexcept {
    if (!std::isfinite(frameDelta) || frameDelta < 0.0 ||
        requestedSubsteps == 0 || maxExecutedSubsteps == 0) {
        return {};
    }

    const auto executed = static_cast<std::uint32_t>(
        std::min<std::uint64_t>(requestedSubsteps, maxExecutedSubsteps)
    );

    return SubstepPlan{
        .requestedSubsteps = requestedSubsteps,
        .executedSubsteps = executed,
        .deltaPerSubstep = frameDelta / static_cast<double>(executed),
        .capped = requestedSubsteps > executed,
        .valid = true
    };
}

} // namespace subbot::core
