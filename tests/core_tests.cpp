#include <subbot/core/FrameStepper.hpp>
#include <subbot/core/InputTimeline.hpp>
#include <subbot/core/Substep.hpp>
#include <subbot/core/Trajectory.hpp>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

int main() {
    using namespace subbot::core;

    std::uint64_t parsed = 0;
    assert(parseSubFps("18446744073709551615", parsed));
    assert(parsed == std::numeric_limits<std::uint64_t>::max());
    assert(!parseSubFps("18446744073709551616", parsed));
    assert(!parseSubFps("0", parsed));
    assert(!parseSubFps("-1", parsed));

    const auto plan = makeSubstepPlan(
        1.0 / 60.0,
        std::numeric_limits<std::uint64_t>::max(),
        4096
    );
    assert(plan.valid);
    assert(plan.requestedSubsteps == std::numeric_limits<std::uint64_t>::max());
    assert(plan.executedSubsteps == 4096);
    assert(plan.capped);
    assert(plan.deltaPerSubstep > 0.0);

    const auto manualDelta = manualSubstepDelta(1.0, 4);
    assert(manualDelta > 0.0);
    assert(std::abs(manualDelta - (1.0 / 960.0)) < 1.0e-15);
    assert(std::abs(manualSubstepDelta(0.5, 2) - (1.0 / 960.0)) < 1.0e-15);
    assert(manualSubstepDelta(1.0, 0) == 0.0);
    const auto maxRateDelta = manualSubstepDelta(
        1.0, std::numeric_limits<std::uint64_t>::max());
    assert(maxRateDelta > 0.0);
    assert(std::isfinite(maxRateDelta));
    assert(manualSubstepDelta(std::numeric_limits<double>::infinity(), 4) == 0.0);
    assert(resolveFrameDelta(0.0, maxRateDelta, true) == maxRateDelta);
    assert(resolveFrameDelta(0.0, maxRateDelta, false) == 0.0);
    assert(resolveFrameDelta(1.0 / 60.0, 0.0, false) == 1.0 / 60.0);
    assert(resolveFrameDelta(
        1.0 / 60.0, std::numeric_limits<double>::quiet_NaN(), true
    ) == 1.0 / 60.0);

    FrameSubstep cursor{7, 9};
    assert(advance(cursor, 1, 10));
    assert((cursor == FrameSubstep{8, 0}));
    assert(retreat(cursor, 1, 10));
    assert((cursor == FrameSubstep{7, 9}));

    FrameSubstep overflowCursor{
        std::numeric_limits<std::uint64_t>::max(),
        9
    };
    const auto unchanged = overflowCursor;
    assert(!advance(overflowCursor, 1, 10));
    assert(overflowCursor == unchanged);

    FrameSubstep origin{};
    assert(!retreat(origin, 1, 10));
    assert((origin == FrameSubstep{0, 0}));

    FrameSubstep wideCursor{};
    assert(advance(
        wideCursor,
        std::numeric_limits<std::uint64_t>::max(),
        std::numeric_limits<std::uint64_t>::max()
    ));
    assert((wideCursor == FrameSubstep{1, 0}));
    assert(retreat(
        wideCursor,
        std::numeric_limits<std::uint64_t>::max(),
        std::numeric_limits<std::uint64_t>::max()
    ));
    assert((wideCursor == FrameSubstep{0, 0}));

    InputTimeline timeline;
    assert(timeline.enqueue({1, 2}, 10, 1, true));
    assert(timeline.enqueue({1, 2}, 10, 1, false));
    assert(timeline.enqueue({0, 9}, 10, 2, true));
    assert(!timeline.enqueue({1, 10}, 10, 1, true));

    const auto sameStamp = timeline.eventsAt({1, 2});
    assert(sameStamp.size() == 2);
    assert(sameStamp[0].down);
    assert(!sameStamp[1].down);
    timeline.discardBefore({1, 2});
    assert(timeline.size() == 2);

    std::vector<TrajectorySample> path;
    assert(predictConstantAcceleration(
        KinematicState{0.0, 0.0, 0.0, 0.0},
        Acceleration2D{0.0, -9.8},
        2.0,
        2,
        path
    ));
    assert(path.size() == 3);
    assert(std::abs(path.front().y) < 1e-12);
    assert(std::abs(path.back().y - (-19.6)) < 1e-9);

    assert(!predictConstantAcceleration(
        KinematicState{},
        Acceleration2D{},
        -1.0,
        8,
        path
    ));
    assert(path.empty());

    return 0;
}
