#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/EnhancedGameObject.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/binding/CheckpointObject.hpp>

#include "Runtime.hpp"
#include "SubbotImGui.hpp"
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
        // Draw from the object-layer coordinate system every update. This is
        // intentionally not a one-shot visit callback: hitboxes are rebuilt
        // continuously while the level and its objects are changing.
        g_hitboxes.draw(this);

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
            subbot::trajectory::mergeDistance(m_gameState.m_cameraZoom)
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
    subbot::ui::initialize();
    subbot::physics::reset();
    log::info("Subbot1 2.2091 Android physics pipeline loaded.");
}
