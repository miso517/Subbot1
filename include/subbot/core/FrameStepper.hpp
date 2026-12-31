#pragma once

#include <cstdint>
#include <limits>

namespace subbot::core {

struct FrameSubstep {
    std::uint64_t frame = 0;
    std::uint64_t substep = 0;

    friend constexpr bool operator==(const FrameSubstep&, const FrameSubstep&) = default;

    friend constexpr bool operator<(const FrameSubstep& lhs, const FrameSubstep& rhs) noexcept {
        return lhs.frame < rhs.frame ||
            (lhs.frame == rhs.frame && lhs.substep < rhs.substep);
    }
};

// Moves a cursor forward by an arbitrary number of substeps.
// Returns false and leaves cursor unchanged if the input is invalid or frame
// arithmetic would overflow.
[[nodiscard]] inline bool advance(
    FrameSubstep& cursor,
    std::uint64_t amount,
    std::uint64_t substepsPerFrame
) noexcept {
    if (substepsPerFrame == 0 || cursor.substep >= substepsPerFrame) {
        return false;
    }

    const auto wholeFrames = amount / substepsPerFrame;
    const auto remainder = amount % substepsPerFrame;

    auto nextSubstep = cursor.substep;
    bool carryFrame = false;

    if (remainder != 0) {
        const auto untilNextFrame = substepsPerFrame - remainder;
        if (cursor.substep >= untilNextFrame) {
            nextSubstep = cursor.substep - untilNextFrame;
            carryFrame = true;
        } else {
            nextSubstep = cursor.substep + remainder;
        }
    }

    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    if (wholeFrames > max - cursor.frame) {
        return false;
    }

    auto nextFrame = cursor.frame + wholeFrames;
    if (carryFrame) {
        if (nextFrame == max) {
            return false;
        }
        ++nextFrame;
    }

    cursor = FrameSubstep{nextFrame, nextSubstep};
    return true;
}

// Moves a cursor backward by an arbitrary number of substeps.
// Returns false and leaves cursor unchanged if the operation would underflow.
[[nodiscard]] inline bool retreat(
    FrameSubstep& cursor,
    std::uint64_t amount,
    std::uint64_t substepsPerFrame
) noexcept {
    if (substepsPerFrame == 0 || cursor.substep >= substepsPerFrame) {
        return false;
    }

    const auto wholeFrames = amount / substepsPerFrame;
    const auto remainder = amount % substepsPerFrame;

    auto nextSubstep = cursor.substep;
    bool borrowFrame = false;

    if (remainder != 0) {
        if (cursor.substep >= remainder) {
            nextSubstep = cursor.substep - remainder;
        } else {
            nextSubstep = substepsPerFrame - (remainder - cursor.substep);
            borrowFrame = true;
        }
    }

    if (borrowFrame && wholeFrames == std::numeric_limits<std::uint64_t>::max()) {
        return false;
    }

    const auto framesToSubtract = wholeFrames + static_cast<std::uint64_t>(borrowFrame);
    if (framesToSubtract > cursor.frame) {
        return false;
    }

    cursor = FrameSubstep{cursor.frame - framesToSubtract, nextSubstep};
    return true;
}

} // namespace subbot::core
