#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace subbot::core {

inline constexpr std::uint32_t kMaxTrajectorySegments = 512;

struct KinematicState {
    double x = 0.0;
    double y = 0.0;
    double velocityX = 0.0;
    double velocityY = 0.0;
};

struct Acceleration2D {
    double x = 0.0;
    double y = 0.0;
};

struct TrajectorySample {
    double elapsedSeconds = 0.0;
    double x = 0.0;
    double y = 0.0;
};

// Constant-acceleration preview only. This deliberately does not claim to
// predict GD collisions, portals, pads, orbs, gravity flips, or speed changes.
[[nodiscard]] inline bool predictConstantAcceleration(
    const KinematicState& start,
    const Acceleration2D& acceleration,
    double horizonSeconds,
    std::uint32_t requestedSegments,
    std::vector<TrajectorySample>& output
) {
    output.clear();

    if (!std::isfinite(start.x) || !std::isfinite(start.y) ||
        !std::isfinite(start.velocityX) || !std::isfinite(start.velocityY) ||
        !std::isfinite(acceleration.x) || !std::isfinite(acceleration.y) ||
        !std::isfinite(horizonSeconds) || horizonSeconds < 0.0 ||
        requestedSegments == 0) {
        return false;
    }

    const auto segments = std::min(requestedSegments, kMaxTrajectorySegments);
    output.reserve(static_cast<std::size_t>(segments) + 1);

    for (std::uint32_t index = 0; index <= segments; ++index) {
        const auto t = horizonSeconds * static_cast<double>(index) /
            static_cast<double>(segments);
        const auto halfTimeSquared = 0.5 * t * t;

        const auto x = start.x + start.velocityX * t + acceleration.x * halfTimeSquared;
        const auto y = start.y + start.velocityY * t + acceleration.y * halfTimeSquared;

        if (!std::isfinite(x) || !std::isfinite(y)) {
            output.clear();
            return false;
        }

        output.push_back(TrajectorySample{t, x, y});
    }

    return true;
}

} // namespace subbot::core
