#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/EnhancedGameObject.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/binding/CheckpointObject.hpp>

#include "Runtime.hpp"
#include "HoldRepeatMenuItem.hpp"
#include "SubbotPanel.hpp"
#include "trajectory/Renderer.hpp"
#include "trajectory/Simulator.hpp"
#include "trajectory/Hitboxes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <time.h>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {
std::unique_ptr<subbot::trajectory::Renderer> g_trajectoryRenderer;
subbot::trajectory::Hitboxes g_hitboxes;

cocos2d::CCDrawNode* makeHudGlassSurface(
    float width,
    float height,
    cocos2d::ccColor4F fill
) {
    auto* node = cocos2d::CCDrawNode::create();
    if (!node) return nullptr;
    node->setContentSize({width, height});
    node->setAnchorPoint({0.5f, 0.5f});
    node->disableDrawArea();

    const float radius = std::min(12.f, std::min(width, height) * 0.28f);
    constexpr int segmentsPerCorner = 7;
    std::array<cocos2d::CCPoint, segmentsPerCorner * 4> vertices{};
    const cocos2d::CCPoint centers[4] = {
        {radius, radius},
        {width - radius, radius},
        {width - radius, height - radius},
        {radius, height - radius}
    };
    const float starts[4] = {180.f, 270.f, 0.f, 90.f};
    std::size_t index = 0;
    for (int corner = 0; corner < 4; ++corner) {
        for (int step = 0; step < segmentsPerCorner; ++step) {
            const float angle = CC_DEGREES_TO_RADIANS(
                starts[corner] + 90.f * step /
                    static_cast<float>(segmentsPerCorner - 1)
            );
            vertices[index++] = cocos2d::CCPoint(
                centers[corner].x + std::cos(angle) * radius,
                centers[corner].y + std::sin(angle) * radius
            );
        }
    }

    node->drawPolygon(
        vertices.data(),
        static_cast<unsigned int>(vertices.size()),
        fill,
        0.85f,
        ccc4f(0.79f, 0.91f, 1.0f, 0.34f)
    );
    node->drawSegment(
        {radius + 5.f, height - 2.5f},
        {width - radius - 5.f, height - 2.5f},
        1.0f,
        ccc4f(0.96f, 0.99f, 1.0f, 0.24f)
    );
    return node;
}
}

namespace subbot::physics {

struct TimedInput {
    int button = 1;
    bool player2 = false;
    bool down = false;
    bool synthetic = false;
};

struct Step {
    std::vector<TimedInput> inputs;
    double deltaFactor = 1.0;
    bool endStep = true;
    std::uint64_t tick = 0;
    double fraction = 1.0;
    std::uint64_t substep = 0;
};

struct Boundary {
    double fraction = 0.0;
    std::uint64_t substep = 0;
    std::vector<TimedInput> inputs;
};

std::deque<Step> stepQueue;
std::vector<PlayerButtonCommand> inputVector;
std::vector<TimedInput> pendingInputs;
std::vector<TimedInput> pausedTouchInputs;
std::uint64_t pendingTick = 0;
double pendingFraction = 0.0;
std::uint64_t pendingSubstep = 0;
std::uint64_t nextCommandTick = 0;

struct BackstepSnapshot {
    CheckpointObject* checkpoint = nullptr;
    std::uint64_t nextTick = 0;
    std::uint64_t nextSubstep = 0;
    std::size_t playbackIndex = 0;
    std::size_t macroSize = 0;
    bool playing = false;
};
std::deque<BackstepSnapshot> backstepHistory;
constexpr std::size_t kMaxBackstepSnapshots = 120;

void reset();

double lastFrameTime = 0.0;
double currentFrameTime = 0.0;
float lastSchedulerDelta = 0.0f;
bool firstFrame = true;
bool skipUpdate = true;
bool inputThisStep = false;
bool p1Split = false;
bool p2Split = false;
bool midStep = false;
bool clickOnSteps = false;
float rotationDelta = 0.0f;
cocos2d::CCPoint p1Position{};
cocos2d::CCPoint p2Position{};

constexpr double kSmallestStep = std::numeric_limits<float>::min();
constexpr double kFrameEpsilon = 1.0e-9;

double getCurrentTimestamp() {
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<double>(now.tv_sec) +
        static_cast<double>(now.tv_nsec) / 1'000'000'000.0;
}

void clearBackstepHistory() {
    for (auto& snapshot : backstepHistory) {
        if (snapshot.checkpoint) snapshot.checkpoint->release();
    }
    backstepHistory.clear();
}

void pushBackstepSnapshot(
    PlayLayer* layer,
    std::uint64_t nextTick,
    std::uint64_t nextSubstep
) {
    auto& s = state();
    if (!layer || !s.stepperEnabled) return;

    auto* checkpoint = layer->createCheckpoint();
    if (!checkpoint) return;
    checkpoint->retain();

    if (!backstepHistory.empty() &&
        backstepHistory.back().nextTick == nextTick &&
        backstepHistory.back().nextSubstep == nextSubstep) {
        backstepHistory.back().checkpoint->release();
        backstepHistory.pop_back();
    }

    backstepHistory.push_back({
        checkpoint, nextTick, nextSubstep,
        s.playbackIndex, s.macro.size(), s.playing
    });

    while (backstepHistory.size() > kMaxBackstepSnapshots) {
        backstepHistory.front().checkpoint->release();
        backstepHistory.pop_front();
    }
}

void beginBackstepHistory(PlayLayer* layer) {
    clearBackstepHistory();
    if (!layer) return;
    const auto& s = state();
    pushBackstepSnapshot(layer, s.timelineTick, s.stepperSubstepIndex);
}

void captureBackstepSnapshot(PlayLayer* layer, const Step& step) {
    auto& s = state();
    const auto total = static_cast<std::uint64_t>(substepsPerPhysicsTick());
    auto nextTick = step.tick;
    auto nextSubstep = std::min(step.substep, total);
    if (nextSubstep >= total) {
        if (nextTick != std::numeric_limits<std::uint64_t>::max()) ++nextTick;
        nextSubstep = 0;
    }
    pushBackstepSnapshot(layer, nextTick, nextSubstep);
}

bool stepBackward(PlayLayer* layer) {
    auto& s = state();
    if (!layer || !s.stepperEnabled || !s.stepperPaused ||
        backstepHistory.size() < 2) {
        return false;
    }

    backstepHistory.back().checkpoint->release();
    backstepHistory.pop_back();
    const auto& target = backstepHistory.back();

    layer->loadFromCheckpoint(target.checkpoint);
    layer->m_queuedButtons.clear();
    s.timelineTick = target.nextTick;
    s.stepperSubstepIndex = target.nextSubstep;
    s.displayedCursor.frame = target.nextTick;
    s.displayedCursor.substep = target.nextSubstep;
    s.playbackIndex = target.playbackIndex;
    s.playing = target.playing;
    if (s.recording && s.macro.size() > target.macroSize)
        s.macro.resize(target.macroSize);
    clearAdvanceQueue();
    s.stepperPaused = true;
    reset();
    return true;
}

void reset() {
    stepQueue.clear();
    subbot::clearAdvanceQueue();
    inputVector.clear();
    pendingInputs.clear();
    pausedTouchInputs.clear();
    pendingTick = 0;
    pendingFraction = 0.0;
    pendingSubstep = 0;
    nextCommandTick = state().timelineTick;
    firstFrame = true;
    skipUpdate = true;
    inputThisStep = false;
    p1Split = false;
    p2Split = false;
    midStep = false;
}

void resetCollisionLogDecomp(PlayerObject& player) {
    if (player.m_collisionLogTop) player.m_collisionLogTop->removeAllObjects();
    if (player.m_collisionLogBottom) player.m_collisionLogBottom->removeAllObjects();
    if (player.m_collisionLogLeft) player.m_collisionLogLeft->removeAllObjects();
    if (player.m_collisionLogRight) player.m_collisionLogRight->removeAllObjects();
    player.m_lastCollisionLeft = -1;
    player.m_lastCollisionRight = -1;
    player.m_lastCollisionBottom = -1;
    player.m_lastCollisionTop = -1;
}

std::uint32_t calculateStepCount(double delta, float timewarp) {
    const double divisor = std::max(0.0001, static_cast<double>(std::min(1.0f, timewarp)));
    const double count = std::max(1.0, (delta * 60.0 / divisor) * 4.0);
    return static_cast<std::uint32_t>(std::clamp(
        std::llround(count), 1LL, 4096LL
    ));
}

void addBoundary(std::vector<Boundary>& boundaries, double fraction,
                 std::uint64_t substep, TimedInput const* input = nullptr) {
    Boundary boundary{};
    boundary.fraction = std::clamp(fraction, 0.0, 1.0);
    boundary.substep = substep;
    if (input) boundary.inputs.push_back(*input);
    boundaries.push_back(std::move(boundary));
}

void buildStepQueue(
    PlayLayer* layer,
    std::uint32_t stepCount,
    bool allowFirstFrame,
    bool manualSubstep = false,
    double exactFrameDelta = 0.0
) {
    auto& s = state();
    stepQueue.clear();
    pendingInputs.clear();

    if (!layer || stepCount == 0) {
        skipUpdate = true;
        return;
    }

    skipUpdate = false;
    const auto firstTick = s.timelineTick;
    const auto totalSubdivisions = substepsPerPhysicsTick();
    const auto segmentIndex = s.stepperSubstepIndex;
    // Never expand the configured 64-bit rate into per-frame work.
    const std::uint32_t subdivisions = 1u;
    nextCommandTick = firstTick;
    s.displayedCursor.frame = firstTick;
    s.displayedCursor.substep = manualSubstep ? segmentIndex : 0;

    if (firstFrame && !allowFirstFrame) {
        firstFrame = false;
        lastFrameTime = currentFrameTime;
        inputVector.clear();
        layer->m_queuedButtons.clear();
        stepQueue.clear();
        skipUpdate = true;
        if (stepCount <= std::numeric_limits<std::uint64_t>::max() - s.timelineTick)
            s.timelineTick += stepCount;
        else
            s.timelineTick = std::numeric_limits<std::uint64_t>::max();
        return;
    }
    firstFrame = false;

    if (s.cbfEnabled) {
        inputVector.insert(inputVector.end(),
            layer->m_queuedButtons.begin(), layer->m_queuedButtons.end());
        layer->m_queuedButtons.clear();
        std::stable_sort(inputVector.begin(), inputVector.end(),
            [](PlayerButtonCommand const& a, PlayerButtonCommand const& b) {
                return a.m_timestamp < b.m_timestamp;
            });
    }

    const double frameDelta = subbot::core::resolveFrameDelta(
        currentFrameTime - lastFrameTime,
        exactFrameDelta,
        allowFirstFrame
    );
    const double physicsStepDelta = frameDelta / static_cast<double>(stepCount);

    std::size_t inputIndex = 0;

    for (std::uint32_t tickIndex = 0; tickIndex < stepCount; ++tickIndex) {
        const auto offset = static_cast<std::uint64_t>(tickIndex);
        const auto tick = firstTick <= std::numeric_limits<std::uint64_t>::max() - offset
            ? firstTick + offset
            : std::numeric_limits<std::uint64_t>::max();
        const double tickStart = lastFrameTime + physicsStepDelta * tickIndex;
        const double tickEnd = tickStart + physicsStepDelta;
        std::vector<Boundary> boundaries;
        boundaries.reserve(8);

        // Paused touch edges are captured by the scheduler and applied
        // to PlayerObject directly before this manual physics update. They
        // do not belong in the timestamp queue a second time.


        // The configured Sub-FPS count is advanced one subdivision at a time.
        // Do not preallocate or iterate across all subdivisions here.

        // Native input commands are timestamped by Geometry Dash. Consume only
        // commands which belong to this physics interval; retain later ones.
        if (s.cbfEnabled && physicsStepDelta > 0.0) {
            while (inputIndex < inputVector.size()) {
                const auto& command = inputVector[inputIndex];
                if (command.m_timestamp > tickEnd + kFrameEpsilon) break;

                TimedInput input{
                    static_cast<int>(command.m_button),
                    command.m_isPlayer2,
                    command.m_isPush,
                    false
                };
                const double fraction =
                    (command.m_timestamp - tickStart) / physicsStepDelta;

                // Record native CBF inputs at their actual timestamp-derived
                // location. Recording them in handleButton() would capture the
                // earlier touch-queue time and then record them a second time
                // when this queue dispatches the command.
                const double localFraction = std::clamp(fraction, 0.0, 1.0);
                const double timelineFraction = manualSubstep
                    ? (static_cast<double>(segmentIndex) + localFraction) /
                        static_cast<double>(totalSubdivisions)
                    : localFraction;

                if (s.recording && tick >= s.recordStartStep &&
                    s.macro.size() < kMaxMacroEvents) {
                    s.macro.push_back({
                        tick - s.recordStartStep,
                        timelineFraction,
                        input.button,
                        input.player2,
                        input.down
                    });
                }

                const auto boundarySubstep = manualSubstep
                    ? segmentIndex + 1
                    : static_cast<std::uint64_t>(std::clamp(
                        std::ceil(localFraction * subdivisions),
                        0.0, static_cast<double>(subdivisions)
                    ));
                addBoundary(boundaries, localFraction, boundarySubstep, &input);
                ++inputIndex;
            }
        }

        // Playback remains aligned to the full 240 Hz tick even when the
        // stepper executes only one configured subdivision.
        if (s.playing && tick >= s.playbackStartStep) {
            const auto relativeTick = tick - s.playbackStartStep;
            while (s.playbackIndex < s.macro.size() &&
                   s.macro[s.playbackIndex].tick < relativeTick) {
                ++s.playbackIndex;
            }

            const double sliceStart = manualSubstep
                ? static_cast<double>(segmentIndex) / totalSubdivisions : 0.0;
            const double sliceEnd = manualSubstep
                ? static_cast<double>(segmentIndex + 1) / totalSubdivisions : 1.0;

            while (s.playbackIndex < s.macro.size() &&
                   s.macro[s.playbackIndex].tick == relativeTick) {
                const auto& event = s.macro[s.playbackIndex];
                if (manualSubstep && event.fraction < sliceStart - 1.0e-9) {
                    ++s.playbackIndex;
                    continue;
                }
                if (event.fraction > sliceEnd + 1.0e-9) break;

                ++s.playbackIndex;
                const double localFraction = manualSubstep
                    ? std::clamp((event.fraction - sliceStart) * totalSubdivisions, 0.0, 1.0)
                    : event.fraction;
                TimedInput input{event.button, event.player2, event.down, true};
                const auto boundarySubstep = manualSubstep
                    ? segmentIndex + 1
                    : static_cast<std::uint64_t>(std::clamp(
                        std::ceil(event.fraction * subdivisions),
                        0.0, static_cast<double>(subdivisions)
                    ));
                addBoundary(boundaries, localFraction, boundarySubstep, &input);
            }
            if (s.playbackIndex >= s.macro.size()) s.playing = false;
        }

        std::stable_sort(boundaries.begin(), boundaries.end(),
            [](Boundary const& a, Boundary const& b) {
                return a.fraction < b.fraction;
            });

        // Do not coalesce input boundaries that share a timestamp. The
        // CBF stepper intentionally gives each event a tiny positive interval:
        // DOWN is applied, the player updates, then UP is applied. Coalescing
        // both transitions makes quick taps indistinguishable from no click.
        std::stable_sort(boundaries.begin(), boundaries.end(),
            [](Boundary const& a, Boundary const& b) {
                return a.fraction < b.fraction;
            });

        double previousFraction = 0.0;
        for (auto& boundary : boundaries) {
            const double interval = std::max(
                kSmallestStep, boundary.fraction - previousFraction);
            stepQueue.push_back(Step{
                std::move(boundary.inputs),
                interval,
                false,
                tick,
                boundary.fraction,
                boundary.substep
            });
            previousFraction = boundary.fraction;
        }

        const double finalInterval = std::max(
            kSmallestStep, 1.0 - previousFraction);
        stepQueue.push_back(Step{
            {},
            finalInterval,
            true,
            tick,
            1.0,
            manualSubstep ? segmentIndex + 1 : subdivisions
        });
    }

    if (inputIndex > 0) {
        inputVector.erase(inputVector.begin(), inputVector.begin() +
            static_cast<std::ptrdiff_t>(inputIndex));
    }

    lastFrameTime = currentFrameTime;
    if (manualSubstep) {
        if (segmentIndex + 1 >= totalSubdivisions) {
            s.stepperSubstepIndex = 0;
            if (s.timelineTick != std::numeric_limits<std::uint64_t>::max())
                ++s.timelineTick;
        } else {
            s.stepperSubstepIndex = segmentIndex + 1;
        }
    } else {
        s.stepperSubstepIndex = 0;
        if (stepCount <= std::numeric_limits<std::uint64_t>::max() - s.timelineTick)
            s.timelineTick += stepCount;
        else
            s.timelineTick = std::numeric_limits<std::uint64_t>::max();
    }
}

Step popStepQueue() {
    auto& s = state();
    auto* layer = PlayLayer::get();

    // Apply the previous boundary's input directly to PlayerObject before
    // simulating the interval that follows it. handleButton() only re-queues
    // commands after processCommands has already run in this update.
    if (layer && !pendingInputs.empty()) {
        s.activePhysicsTick = pendingTick;
        s.activeFraction = pendingFraction;
        s.activeSubstep = pendingSubstep;
        for (const auto& input : pendingInputs) {
            auto* player = input.player2 ? layer->m_player2 : layer->m_player1;
            if (!player) continue;
            const bool wasInjecting = s.injecting;
            s.injecting = true;
            const auto button = static_cast<PlayerButton>(input.button);
            if (input.down) player->pushButton(button);
            else player->releaseButton(button);
            s.injecting = wasInjecting;
        }
    }
    pendingInputs.clear();

    if (stepQueue.empty()) return Step{};

    Step result = std::move(stepQueue.front());
    stepQueue.pop_front();

    pendingInputs = result.inputs;
    pendingTick = result.tick;
    pendingFraction = result.fraction;
    pendingSubstep = result.substep;
    s.activeSubstep = result.substep;
    s.displayedCursor.frame = result.tick;
    const auto substepCount = static_cast<std::uint64_t>(substepsPerPhysicsTick());
    s.displayedCursor.substep = result.substep > 0
        ? std::min(result.substep, substepCount) - 1
        : 0;
    ++s.executedSubsteps;
    return result;
}

} // namespace subbot::physics

class $modify(SubbotMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        auto* menu = this->getChildByID("bottom-menu");
        if (!menu) return true;
        auto* label = CCLabelBMFont::create("SUBBOT", "bigFont.fnt");
        if (!label) return true;
        label->setScale(0.45f);
        auto* button = CCMenuItemSpriteExtra::create(
            label, this, menu_selector(SubbotMenuLayer::onSubbotButton));
        if (!button) return true;
        button->setID("open-panel"_spr);
        menu->addChild(button);
        menu->updateLayout();
        return true;
    }

    void onSubbotButton(CCObject*) {
        if (auto* panel = SubbotPanel::create()) panel->show();
    }
};

class $modify(SubbotScheduler, CCScheduler) {
    void update(float dt) {
        using namespace subbot::physics;
        auto& s = subbot::state();
        currentFrameTime = getCurrentTimestamp();
        lastSchedulerDelta = std::clamp(dt, 0.0f, 0.25f);
        ++s.renderedFrames;

        auto* playLayer = PlayLayer::get();
        if (s.stepperEnabled && s.stepperPaused) {
            // Mobile input is initially stored in m_queuedButtons; with a
            // paused scheduler it never reaches handleButton/processCommands.
            // Capture the real GD command queue before the paused-frame clear.
            // This is the missing Echo-like behavior: touch anywhere, then
            // advance, and the queued press is applied in that exact advance.
            if (playLayer && !playLayer->m_queuedButtons.empty()) {
                for (const auto& command : playLayer->m_queuedButtons) {
                    const int button = static_cast<int>(command.m_button);
                    if (button >= 1 && button <= 3) {
                        pausedTouchInputs.push_back(TimedInput{
                            button,
                            command.m_isPlayer2,
                            command.m_isPush,
                            true
                        });
                    }
                }
                playLayer->m_queuedButtons.clear();
            }

            if (s.advanceQueue.empty()) {
                lastFrameTime = currentFrameTime;
                inputVector.clear();
                stepQueue.clear();
                pendingInputs.clear();
                firstFrame = true;
                skipUpdate = true;
            } else if (playLayer && !pausedTouchInputs.empty()) {
                // Echo-style frame advance: apply the real PlayerObject button
                // edge immediately before this scheduler update. Do not route
                // this back through handleButton(), which only queues another
                // command and can miss the manual physics boundary.
                const auto input = pausedTouchInputs.front();
                pausedTouchInputs.erase(pausedTouchInputs.begin());
                auto* player = input.player2 ? playLayer->m_player2 : playLayer->m_player1;
                if (player) {
                    const bool wasInjecting = s.injecting;
                    s.injecting = true;
                    const auto button = static_cast<PlayerButton>(input.button);
                    if (input.down) player->pushButton(button);
                    else player->releaseButton(button);
                    s.injecting = wasInjecting;
                }
            }
        }

        // The native scheduler gets one real-time update. Any additional
        // queued hold repeats are run through zero-delta scheduler passes:
        // each pass consumes exactly one queued manual advance, while menus,
        // particles and other timed nodes do not receive extra elapsed time.
        CCScheduler::update(dt);
        if (s.stepperEnabled && s.stepperPaused) {
            for (std::uint32_t extra = 0;
                 extra < 12 && !s.advanceQueue.empty();
                 ++extra) {
                CCScheduler::update(0.0f);
            }
        }
    }
};

class $modify(SubbotGameLayer, GJBaseGameLayer) {
    void collisionCheckObjects(
        PlayerObject* player,
        std::vector<GameObject*>* objects,
        int objectCount,
        float dt
    ) {
        auto& simulation = subbot::trajectory::simulator();
        if (simulation.isFakePlayer(player)) {
            subbot::trajectory::simphys::collisionCheckObjects(
                this, player, objects, objectCount, dt
            );
            return;
        }
        GJBaseGameLayer::collisionCheckObjects(player, objects, objectCount, dt);
    }

    void teleportPlayer(TeleportPortalObject* portal, PlayerObject* player) {
        if (subbot::trajectory::simulator().isFakePlayer(player)) {
            subbot::trajectory::simphys::teleportPlayer(this, portal, player);
            return;
        }
        GJBaseGameLayer::teleportPlayer(portal, player);
    }

    void flipGravity(PlayerObject* player, bool upsideDown, bool noEffects) {
        if (subbot::trajectory::simulator().isFakePlayer(player)) {
            subbot::trajectory::simphys::flipGravity(player, upsideDown);
            return;
        }
        GJBaseGameLayer::flipGravity(player, upsideDown, noEffects);
    }

    static void onModify(auto& self) {
        (void)self.setHookPriority("GJBaseGameLayer::handleButton", Priority::VeryEarly);
        (void)self.setHookPriority("GJBaseGameLayer::getModifiedDelta", Priority::VeryEarly);
    }

    double getModifiedDelta(float dt) {
        using namespace subbot::physics;
        auto& s = subbot::state();
        auto* layer = PlayLayer::get();
        if (!layer || static_cast<GJBaseGameLayer*>(layer) != static_cast<GJBaseGameLayer*>(this)) {
            return GJBaseGameLayer::getModifiedDelta(dt);
        }

        bool manualAdvance = false;
        bool manualSubstep = false;
        double modifiedDelta = 0.0;

        if (s.stepperEnabled && s.stepperPaused) {
            const auto requestedAdvance = subbot::takeAdvance();
            if (requestedAdvance == subbot::StepAdvance::None) return 0.0;

            manualAdvance = true;
            if (requestedAdvance == subbot::StepAdvance::Substep) {
                // Geometry Dash's getModifiedDelta rounds to 1/240-second
                // quanta. A 1/(240*N) substep therefore rounds to zero if it
                // is passed through that function. Manual substeps deliberately
                // bypass that quantizer and return the exact positive delta.
                manualSubstep = true;
                const auto subdivisions = subbot::substepsPerPhysicsTick();
                const double quantum = subbot::core::manualSubstepDelta(
                    layer->m_gameState.m_timeWarp, subdivisions
                );
                layer->m_extraDelta = 0.0;
                currentFrameTime = lastFrameTime + quantum;
                modifiedDelta = quantum;
            } else if (requestedAdvance == subbot::StepAdvance::PhysicsTick) {
                // Feed exactly one vanilla 240 Hz quantum to GD. The CBF
                // splitter below subdivides the player update within that tick.
                const float timewarp = std::min(1.0f, layer->m_gameState.m_timeWarp);
                const float quantum = std::max(0.0001f, timewarp) / 240.0f;
                layer->m_extraDelta = quantum;
                currentFrameTime = lastFrameTime + quantum;
                modifiedDelta = GJBaseGameLayer::getModifiedDelta(0.0f);
            } else {
                // Extra repeat passes carry dt=0 to avoid advancing unrelated
                // scheduler nodes; reuse the last live frame delta only for
                // the explicitly requested FRAME step.
                const float frameDelta = dt > 0.0f ? dt : lastSchedulerDelta;
                modifiedDelta = GJBaseGameLayer::getModifiedDelta(frameDelta);
            }
            s.stepperPaused = true;
        } else {
            modifiedDelta = GJBaseGameLayer::getModifiedDelta(dt);
        }

        if (modifiedDelta <= 0.0) {
            skipUpdate = true;
            return modifiedDelta;
        }

        const auto count = manualSubstep ? 1u : calculateStepCount(
            modifiedDelta, layer->m_gameState.m_timeWarp);
        buildStepQueue(
            layer, count, manualAdvance, manualSubstep,
            manualAdvance ? modifiedDelta : 0.0
        );
        return modifiedDelta;
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto& s = subbot::state();
        auto* layer = PlayLayer::get();
        if (layer && static_cast<GJBaseGameLayer*>(layer) == static_cast<GJBaseGameLayer*>(this) && !s.cbfEnabled) {
            s.activePhysicsTick = subbot::physics::nextCommandTick;
            s.activeFraction = 0.0;
            s.activeSubstep = 0;
            if (subbot::physics::nextCommandTick !=
                std::numeric_limits<std::uint64_t>::max())
                ++subbot::physics::nextCommandTick;
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& s = subbot::state();

        // Capture gameplay touches while paused. They are injected at the
        // beginning of the next >SUB / >FRAME advance.
        if (s.stepperEnabled && s.stepperPaused && !s.injecting) {
            if (button >= 1 && button <= 3) {
                subbot::physics::pausedTouchInputs.push_back(
                    subbot::physics::TimedInput{button, !isPlayer1, down, true}
                );
            }
            return;
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        // With CBF enabled, native touches are recorded from the timestamped
        // queue in buildStepQueue(). This hook is only the precise source for
        // vanilla/non-CBF inputs; replay dispatch is excluded by injecting.
        if (!s.recording || s.injecting || s.cbfEnabled ||
            s.macro.size() >= subbot::kMaxMacroEvents)
            return;

        const auto tick = s.activePhysicsTick >= s.recordStartStep
            ? s.activePhysicsTick - s.recordStartStep
            : 0;
        s.macro.push_back({
            tick,
            std::clamp(s.activeFraction, 0.0, 1.0),
            button,
            !isPlayer1,
            down
        });
    }
};

class $modify(SubbotPlayerObject, PlayerObject) {
    void incrementJumps() {
        if (subbot::trajectory::simulator().isFakePlayer(this)) return;
        PlayerObject::incrementJumps();
    }

    void playDeathEffect() {
        if (subbot::trajectory::simulator().isFakePlayer(this)) return;
        PlayerObject::playDeathEffect();
    }

    void playSpawnEffect() {
        if (subbot::trajectory::simulator().isFakePlayer(this)) return;
        PlayerObject::playSpawnEffect();
    }

    void playSpiderDashEffect(CCPoint from, CCPoint to) {
        if (subbot::trajectory::simulator().isFakePlayer(this)) return;
        PlayerObject::playSpiderDashEffect(from, to);
    }

    void removePendingCheckpoint() {
        if (subbot::trajectory::simulator().isFakePlayer(this)) return;
        PlayerObject::removePendingCheckpoint();
    }

    void tryPlaceCheckpoint() {
        if (subbot::trajectory::simulator().isFakePlayer(this)) {
            m_shouldTryPlacingCheckpoint = false;
            return;
        }
        PlayerObject::tryPlaceCheckpoint();
    }

    void ringJump(RingObject* ring, bool skipCheck) {
        if (subbot::trajectory::simulator().isFakePlayer(this)) {
            subbot::trajectory::simphys::ringJump(this, ring);
            return;
        }
        PlayerObject::ringJump(ring, skipCheck);
    }

    void bumpPlayer(float force, int objectType, bool noEffects, GameObject* object) {
        if (subbot::trajectory::simulator().isFakePlayer(this)) {
            subbot::trajectory::simphys::bumpPlayer(
                this, force, objectType, !noEffects, object
            );
            return;
        }
        PlayerObject::bumpPlayer(force, objectType, noEffects, object);
    }

    void propellPlayer(float force, bool noEffects, int objectType) {
        if (subbot::trajectory::simulator().isFakePlayer(this)) {
            subbot::trajectory::simphys::propellPlayer(
                this, force, noEffects, objectType
            );
            return;
        }
        PlayerObject::propellPlayer(force, noEffects, objectType);
    }

    void startDashing(DashRingObject* ring) {
        if (subbot::trajectory::simulator().isFakePlayer(this)) {
            subbot::trajectory::simphys::startDashing(this, ring);
            return;
        }
        PlayerObject::startDashing(ring);
    }

    void stopDashing() {
        if (subbot::trajectory::simulator().isFakePlayer(this)) {
            subbot::trajectory::simphys::stopDashing(this);
            return;
        }
        PlayerObject::stopDashing();
    }

    bool pushButton(PlayerButton button) {
        auto& s = subbot::state();
        auto* layer = PlayLayer::get();
        if (layer && (this == layer->m_player1 || this == layer->m_player2) &&
            s.stepperEnabled && s.stepperPaused && !s.injecting) {
            subbot::physics::pausedTouchInputs.push_back({
                static_cast<int>(button),
                this == layer->m_player2,
                true,
                true
            });
            return true;
        }
        return PlayerObject::pushButton(button);
    }

    bool releaseButton(PlayerButton button) {
        auto& s = subbot::state();
        auto* layer = PlayLayer::get();
        if (layer && (this == layer->m_player1 || this == layer->m_player2) &&
            s.stepperEnabled && s.stepperPaused && !s.injecting) {
            subbot::physics::pausedTouchInputs.push_back({
                static_cast<int>(button),
                this == layer->m_player2,
                false,
                true
            });
            return true;
        }
        return PlayerObject::releaseButton(button);
    }

    void update(float stepDelta) {
        using namespace subbot::physics;
        auto& s = subbot::state();
        auto* layer = PlayLayer::get();

        if ((layer && this != layer->m_player1) || midStep) {
            if (midStep || !inputThisStep || !layer || this != layer->m_player2)
                PlayerObject::update(stepDelta);
            return;
        }

        inputThisStep = !stepQueue.empty() && !stepQueue.front().endStep;
        if (!stepQueue.empty() && !inputThisStep && !clickOnSteps) {
            // A single manually-stepped subdivision has one terminal queue
            // item. Consume it before the vanilla player update, otherwise the
            // queue would be silently discarded by the next scheduler tick.
            Step step = popStepQueue();
            PlayerObject::update(stepDelta);
            if (!skipUpdate && layer)
                captureBackstepSnapshot(layer, step);
            inputThisStep = false;
            return;
        }

        if (skipUpdate || !layer || !inputThisStep || clickOnSteps) {
            p1Split = false;
            p2Split = false;
            inputThisStep = false;
            PlayerObject::update(stepDelta);
            return;
        }

        bool clickThisStep = false;
        bool releaseThisStep = false;
        for (const auto& step : stepQueue) {
            if (step.endStep) break;
            for (const auto& input : step.inputs) {
                if (input.down) clickThisStep = true;
                else releaseThisStep = true;
            }
        }

        auto* p2 = layer->m_player2;
        const bool isDual = layer->m_gameState.m_isDualMode && p2;
        const bool p1StartedOnGround = this->m_isOnGround;
        const bool p2StartedOnGround = p2 && p2->m_isOnGround;
        p1Position = this->getPosition();
        if (p2) p2Position = p2->getPosition();

        const bool p1TouchingRings = this->m_touchingRings &&
            this->m_touchingRings->count() != 0;
        const bool p2TouchingRings = p2 && p2->m_touchingRings &&
            p2->m_touchingRings->count() != 0;

        const bool p1NotBuffering = p1StartedOnGround ||
            this->m_isDashing ||
            this->m_isDart || this->m_isBird || this->m_isShip || this->m_isSwing ||
            (this->m_isRobot && releaseThisStep) ||
            (p1TouchingRings && clickThisStep) ||
            (isDual && p2TouchingRings && clickThisStep);

        const bool p2NotBuffering = p2 && (
            p2StartedOnGround ||
            p2->m_isDashing ||
            p2->m_isDart || p2->m_isBird || p2->m_isShip || p2->m_isSwing ||
            (p2->m_isRobot && releaseThisStep) ||
            (p2TouchingRings && clickThisStep) ||
            (isDual && p1TouchingRings && clickThisStep)
        );

        p1Split = p1NotBuffering;
        p2Split = p2NotBuffering && isDual;

        Step step{};
        bool firstLoop = true;
        midStep = true;

        do {
            step = popStepQueue();
            const float substepDelta = stepDelta *
                static_cast<float>(std::clamp(step.deltaFactor, kSmallestStep, 1.0));
            rotationDelta = substepDelta;

            if (p1Split) {
                PlayerObject::update(substepDelta);
                if (!step.endStep) {
                    if (firstLoop && ((this->m_yVelocity < 0) ^ this->m_isUpsideDown))
                        this->m_isOnGround = p1StartedOnGround;
                    if (!this->m_isOnSlope || this->m_isDart)
                        layer->checkCollisions(this, 0.0f, true);
                    else
                        layer->checkCollisions(this, stepDelta, true);
                    PlayerObject::updateRotation(substepDelta);
                    resetCollisionLogDecomp(*this);
                }
            } else if (step.endStep) {
                PlayerObject::update(stepDelta);
            }

            if (p2) {
                if (p2Split) {
                    p2->update(substepDelta);
                    if (!step.endStep) {
                        if (firstLoop && ((p2->m_yVelocity < 0) ^ p2->m_isUpsideDown))
                            p2->m_isOnGround = p2StartedOnGround;
                        if (!p2->m_isOnSlope || p2->m_isDart)
                            layer->checkCollisions(p2, 0.0f, true);
                        else
                            layer->checkCollisions(p2, stepDelta, true);
                        p2->updateRotation(substepDelta);
                        resetCollisionLogDecomp(*p2);
                    }
                } else if (step.endStep) {
                    p2->update(stepDelta);
                }
            }

            if (step.endStep || p1Split || p2Split)
                captureBackstepSnapshot(layer, step);
            firstLoop = false;
        } while (!step.endStep);

        midStep = false;
        s.activePhysicsTick = pendingTick;
    }

    void updateRotation(float dt) {
        using namespace subbot::physics;
        auto* layer = PlayLayer::get();

        if (layer && this == layer->m_player1 && p1Split && !midStep) {
            PlayerObject::updateRotation(rotationDelta);
            this->m_lastPosition = p1Position;
        } else if (layer && this == layer->m_player2 && p2Split && !midStep) {
            PlayerObject::updateRotation(rotationDelta);
            this->m_lastPosition = p2Position;
        } else {
            PlayerObject::updateRotation(dt);
        }
    }
};

class $modify(SubbotPlayLayer, PlayLayer) {
    void onSubbotButton(CCObject*) {
        if (auto* panel = SubbotPanel::create()) panel->show();
    }

    void onHudSubstep(CCObject*) {
        auto& s = subbot::state();
        if (!s.stepperEnabled) {
            s.stepperEnabled = true;
            subbot::physics::beginBackstepHistory(PlayLayer::get());
        }
        s.stepperPaused = true;
        subbot::queueAdvance(subbot::StepAdvance::Substep);
    }

    void onHudFrame(CCObject*) {
        auto& s = subbot::state();
        if (!s.stepperEnabled) {
            s.stepperEnabled = true;
            s.stepperPaused = true;
            subbot::physics::beginBackstepHistory(PlayLayer::get());
        }
        s.stepperPaused = true;
        subbot::queueAdvance(subbot::StepAdvance::Frame);
    }

    void onHudBack(CCObject*) {
        // Hold-repeat can call this continuously; do not open an alert on
        // every repeat when there is no history to restore.
        (void)subbot::physics::stepBackward(PlayLayer::get());
    }

    void onHudHitboxes(CCObject*) {
        auto& s = subbot::state();
        s.hitboxesEnabled = !s.hitboxesEnabled;
        if (!s.hitboxesEnabled) s.hitboxTrailEnabled = false;
        subbot::saveSettings();
    }

    void onHudToggle(CCObject*) {
        auto& s = subbot::state();
        s.stepperEnabled = !s.stepperEnabled;
        s.stepperPaused = s.stepperEnabled;
        subbot::clearAdvanceQueue();
        s.stepperSubstepIndex = 0;
        if (s.stepperEnabled)
            subbot::physics::beginBackstepHistory(PlayLayer::get());
        else
            subbot::physics::clearBackstepHistory();
    }

    void onHudTrajectory(CCObject*) {
        auto& s = subbot::state();
        s.trajectoryEnabled = !s.trajectoryEnabled;
        if (!s.trajectoryEnabled) {
            s.trail.clear();
            s.prediction.clear();
            s.hasPreviousTrajectorySample = false;
        }
        subbot::saveSettings();
    }

    void onHudCBF(CCObject*) {
        auto& s = subbot::state();
        s.cbfEnabled = !s.cbfEnabled;
        this->m_queuedButtons.clear();
        if (s.cbfEnabled) {
            this->m_clickBetweenSteps = false;
            this->m_clickOnSteps = false;
        }
        subbot::physics::reset();
        subbot::saveSettings();
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        subbot::physics::reset();
        subbot::physics::clearBackstepHistory();
        auto& s = subbot::state();
        s.timelineTick = 0;
        s.stepperSubstepIndex = 0;
        s.activePhysicsTick = 0;
        s.activeFraction = 0.0;
        s.trail.clear();
        s.prediction.clear();
        s.hasPreviousTrajectorySample = false;
        g_trajectoryRenderer.reset(
            subbot::trajectory::Renderer::create(this)
        );
        g_hitboxes.init(this);
        if (s.trajectoryEnabled)
            subbot::trajectory::simulator().init(this);

        if (s.cbfEnabled) {
            this->m_clickBetweenSteps = false;
            this->m_clickOnSteps = false;
        }

        // Native Cocos version of Silicate's glass dock. Six large controls
        // wrap on portrait displays and stay in one row on landscape screens.
        const auto win = CCDirector::sharedDirector()->getWinSize();
        const float sx = std::clamp(win.width / 780.f, 0.80f, 1.05f);
        const bool compact = win.width < 660.f || win.width < win.height * 1.20f;
        const int columns = compact ? 3 : 6;
        const int rows = compact ? 2 : 1;
        const float buttonWidth = (compact ? 78.f : 84.f) * sx;
        const float buttonHeight = 42.f * sx;
        const float gap = 7.f * sx;
        const float margin = 9.f * sx;
        const float rowWidth = columns * buttonWidth + (columns - 1) * gap;
        const float dockWidth = rowWidth + margin * 2.f;
        const float dockHeight = rows * buttonHeight + (rows - 1) * gap + margin * 2.f;
        const float dockTop = win.height - 7.f * sx;

        auto* dock = makeHudGlassSurface(
            dockWidth, dockHeight,
            ccc4f(0.035f, 0.065f, 0.105f, 0.78f)
        );
        if (dock) {
            dock->setID("subbot-hud-glass-dock");
            dock->setPosition({win.width * 0.5f, dockTop - dockHeight * 0.5f});
            this->addChild(dock, 9998);
        }

        auto* hudMenu = CCMenu::create();
        if (hudMenu) {
            hudMenu->setPosition({0.f, 0.f});
            hudMenu->setID("subbot-hud-menu");
            auto addHud = [&](int index, const char* text,
                              SEL_MenuHandler callback,
                              bool repeatOnHold,
                              cocos2d::ccColor4F fill) {
                auto* glass = makeHudGlassSurface(buttonWidth, buttonHeight, fill);
                if (!glass) return;

                auto* label = CCLabelBMFont::create(text, "bigFont.fnt");
                if (!label) return;
                label->setColor(ccc3(236, 246, 255));
                const float fit = (buttonWidth * 0.84f) /
                    std::max(1.f, label->getContentSize().width);
                label->setScale(std::min(0.43f * sx, fit));
                label->setPosition({buttonWidth * 0.5f, buttonHeight * 0.5f});
                glass->addChild(label, 4);

                CCMenuItemSpriteExtra* item = repeatOnHold
                    ? static_cast<CCMenuItemSpriteExtra*>(
                        HoldRepeatMenuItem::create(glass, this, callback)
                    )
                    : CCMenuItemSpriteExtra::create(glass, this, callback);
                if (!item) return;

                const int row = index / columns;
                const int column = index % columns;
                const float x = win.width * 0.5f - rowWidth * 0.5f +
                    buttonWidth * 0.5f + column * (buttonWidth + gap);
                const float y = dockTop - margin - buttonHeight * 0.5f -
                    row * (buttonHeight + gap);
                item->setPosition({x, y});
                hudMenu->addChild(item);
            };

            addHud(0, "MENU",
                menu_selector(SubbotPlayLayer::onSubbotButton), false,
                ccc4f(0.13f, 0.22f, 0.34f, 0.95f));
            addHud(1, "BACK",
                menu_selector(SubbotPlayLayer::onHudBack), true,
                ccc4f(0.21f, 0.17f, 0.30f, 0.95f));
            addHud(2, "SUBSTEP",
                menu_selector(SubbotPlayLayer::onHudSubstep), true,
                ccc4f(0.08f, 0.27f, 0.42f, 0.96f));
            addHud(3, "FRAME",
                menu_selector(SubbotPlayLayer::onHudFrame), true,
                ccc4f(0.08f, 0.30f, 0.38f, 0.96f));
            addHud(4, "STEP",
                menu_selector(SubbotPlayLayer::onHudToggle), false,
                s.stepperEnabled
                    ? ccc4f(0.10f, 0.38f, 0.28f, 0.96f)
                    : ccc4f(0.14f, 0.24f, 0.33f, 0.96f));
            addHud(5, "HITBOX",
                menu_selector(SubbotPlayLayer::onHudHitboxes), false,
                s.hitboxesEnabled
                    ? ccc4f(0.25f, 0.22f, 0.43f, 0.96f)
                    : ccc4f(0.14f, 0.21f, 0.30f, 0.96f));
            this->addChild(hudMenu, 10000);
        }
                if (s.stepperEnabled) subbot::physics::beginBackstepHistory(this);
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        subbot::physics::reset();
        subbot::physics::clearBackstepHistory();
        auto& s = subbot::state();
        s.stepperSubstepIndex = 0;
        subbot::clearAdvanceQueue();
        if (s.stepperEnabled) subbot::physics::beginBackstepHistory(this);
        s.activePhysicsTick = 0;
        s.activeFraction = 0.0;
        s.trail.clear();
        s.prediction.clear();
        s.hasPreviousTrajectorySample = false;
        s.playbackIndex = 0;
        if (g_trajectoryRenderer) g_trajectoryRenderer->clear();
        g_hitboxes.clearTrail();
        subbot::trajectory::simulator().invalidate();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (subbot::trajectory::simulator().isFakePlayer(player)) {
            subbot::trajectory::simulator().markDead(player);
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void onExit() {
        g_hitboxes.destroy();
        subbot::trajectory::simulator().shutdown();
        g_trajectoryRenderer.reset();
        PlayLayer::onExit();
    }

    void update(float dt) {
        PlayLayer::update(dt);
        auto& s = subbot::state();
        g_hitboxes.attach(this);
        g_hitboxes.saveToTrail(this, dt);

        if (!m_player1) {
            s.trail.clear();
            s.prediction.clear();
            s.hasPreviousTrajectorySample = false;
            if (g_trajectoryRenderer) {
                g_trajectoryRenderer->clear();
                g_trajectoryRenderer->setVisible(false);
            }
            return;
        }

        // Hitboxes are independent of trajectory prediction: the overlay must
        // remain available when the trajectory toggle is off.
        if (!s.trajectoryEnabled) {
            s.trail.clear();
            s.prediction.clear();
            s.hasPreviousTrajectorySample = false;
            if (g_trajectoryRenderer) {
                g_trajectoryRenderer->clear();
                g_trajectoryRenderer->setVisible(false);
            }
            return;
        }

        if (!g_trajectoryRenderer) {
            g_trajectoryRenderer.reset(
                subbot::trajectory::Renderer::create(this)
            );
        }
        if (!g_trajectoryRenderer) return;
        g_trajectoryRenderer->setVisible(true);

        // Trail uses live player positions. Predictions are independently
        // simulated on hidden PlayerObject clones, never on the live player.
        if (s.trajectoryEnabled && dt > 0.0f && s.trajectoryTrailEnabled) {
            s.trail.push_back(g_trajectoryRenderer->convertPlayerPoint(
                m_player1, m_player1->getPosition()
            ));
            if (s.trail.size() > subbot::kMaxTrajectoryPoints)
                s.trail.erase(s.trail.begin());
        } else if (!s.trajectoryEnabled || !s.trajectoryTrailEnabled) {
            s.trail.clear();
        }

        if (s.trajectoryEnabled) {
            subbot::trajectory::simulator().update(this);
        }

        std::vector<subbot::trajectory::Path> paths;
        paths.reserve(s.trail.empty() ? 10 : 11);

        if (s.trajectoryTrailEnabled && !s.trail.empty()) {
            subbot::trajectory::Path trail;
            trail.width = std::max(
                0.75f, static_cast<float>(s.trajectoryWidth * 0.75)
            );
            trail.color = ccc4f(0.12f, 0.88f, 1.0f, 0.82f);
            trail.points = s.trail;
            paths.push_back(std::move(trail));
        }

        if (s.trajectoryEnabled) {
            const auto& predictions = subbot::trajectory::simulator().paths();
            paths.insert(paths.end(), predictions.begin(), predictions.end());
        }

        g_trajectoryRenderer->draw(
            paths,
            subbot::trajectory::mergeDistance(m_gameState.m_cameraZoom),
            this,
            false,
            false,
            dt
        );
    }
};

class $modify(SubbotTrajectoryEnhancedGameObject, EnhancedGameObject) {
    void activatedByPlayer(PlayerObject* player) {
        auto& simulation = subbot::trajectory::simulator();
        if (simulation.isFakePlayer(player)) {
            simulation.rememberActivated(this, player);
            return;
        }
        EnhancedGameObject::activatedByPlayer(player);
    }
};

$on_mod(Loaded) {
    subbot::loadSettings();
    subbot::physics::reset();
    log::info("Subbot1 2.2091 Android physics pipeline loaded.");
}
