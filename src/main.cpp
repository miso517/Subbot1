#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>

#include "Runtime.hpp"
#include "SubbotPanel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <time.h>
#include <utility>
#include <vector>

using namespace geode::prelude;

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
std::uint64_t pendingTick = 0;
double pendingFraction = 0.0;
std::uint64_t pendingSubstep = 0;
std::uint64_t nextCommandTick = 0;

double lastFrameTime = 0.0;
double currentFrameTime = 0.0;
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

void reset() {
    stepQueue.clear();
    inputVector.clear();
    pendingInputs.clear();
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

void buildStepQueue(PlayLayer* layer, std::uint32_t stepCount, bool allowFirstFrame) {
    auto& s = state();
    stepQueue.clear();
    pendingInputs.clear();

    if (!layer || stepCount == 0) {
        skipUpdate = true;
        return;
    }

    skipUpdate = false;
    const auto firstTick = s.timelineTick;
    nextCommandTick = firstTick;
    s.displayedCursor.frame = firstTick;
    s.displayedCursor.substep = 0;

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

    const double frameDelta = std::max(0.0, currentFrameTime - lastFrameTime);
    const double physicsStepDelta = frameDelta / static_cast<double>(stepCount);
    const std::uint32_t subdivisions = substepsPerPhysicsTick();

    std::size_t inputIndex = 0;

    for (std::uint32_t tickIndex = 0; tickIndex < stepCount; ++tickIndex) {
        const auto offset = static_cast<std::uint64_t>(tickIndex);
        const auto tick = firstTick <= std::numeric_limits<std::uint64_t>::max() - offset
            ? firstTick + offset
            : std::numeric_limits<std::uint64_t>::max();
        const double tickStart = lastFrameTime + physicsStepDelta * tickIndex;
        const double tickEnd = tickStart + physicsStepDelta;
        std::vector<Boundary> boundaries;
        boundaries.reserve(static_cast<std::size_t>(subdivisions) + 8);

        // Uniform substep boundaries make the requested Sub-FPS affect player
        // simulation even when no input occurs during the physics tick.
        for (std::uint32_t sub = 1; sub < subdivisions; ++sub) {
            addBoundary(boundaries,
                static_cast<double>(sub) / static_cast<double>(subdivisions), sub);
        }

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
                if (s.recording && tick >= s.recordStartStep &&
                    s.macro.size() < kMaxMacroEvents) {
                    s.macro.push_back({
                        tick - s.recordStartStep,
                        std::clamp(fraction, 0.0, 1.0),
                        input.button,
                        input.player2,
                        input.down
                    });
                }

                addBoundary(boundaries, fraction,
                    static_cast<std::uint64_t>(std::clamp(
                        std::ceil(std::clamp(fraction, 0.0, 1.0) * subdivisions),
                        0.0, static_cast<double>(subdivisions)
                    )), &input);
                ++inputIndex;
            }
        }

        // Recorded bot inputs use the same queue and timing path as CBF inputs.
        if (s.playing && tick >= s.playbackStartStep) {
            const auto relativeTick = tick - s.playbackStartStep;
            while (s.playbackIndex < s.macro.size() &&
                   s.macro[s.playbackIndex].tick < relativeTick) {
                ++s.playbackIndex;
            }
            while (s.playbackIndex < s.macro.size() &&
                   s.macro[s.playbackIndex].tick == relativeTick) {
                const auto& event = s.macro[s.playbackIndex++];
                TimedInput input{
                    event.button, event.player2, event.down, true
                };
                addBoundary(boundaries, event.fraction,
                    static_cast<std::uint64_t>(std::clamp(
                        std::ceil(event.fraction * subdivisions),
                        0.0, static_cast<double>(subdivisions)
                    )), &input);
            }
            if (s.playbackIndex >= s.macro.size()) s.playing = false;
        }

        std::stable_sort(boundaries.begin(), boundaries.end(),
            [](Boundary const& a, Boundary const& b) {
                return a.fraction < b.fraction;
            });

        // Merge coincident native, macro, and uniform boundaries so two
        // simultaneous inputs do not create a zero-duration physics update.
        std::vector<Boundary> merged;
        merged.reserve(boundaries.size());
        for (auto& boundary : boundaries) {
            if (!merged.empty() &&
                std::abs(merged.back().fraction - boundary.fraction) < 1.0e-7) {
                auto& target = merged.back();
                target.substep = std::max(target.substep, boundary.substep);
                target.inputs.insert(target.inputs.end(),
                    boundary.inputs.begin(), boundary.inputs.end());
            } else {
                merged.push_back(std::move(boundary));
            }
        }

        double previousFraction = 0.0;
        for (auto& boundary : merged) {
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
            subdivisions
        });
    }

    if (inputIndex > 0) {
        inputVector.erase(inputVector.begin(), inputVector.begin() +
            static_cast<std::ptrdiff_t>(inputIndex));
    }

    lastFrameTime = currentFrameTime;
    if (stepCount <= std::numeric_limits<std::uint64_t>::max() - s.timelineTick)
        s.timelineTick += stepCount;
    else
        s.timelineTick = std::numeric_limits<std::uint64_t>::max();
}

Step popStepQueue() {
    auto& s = state();
    auto* layer = PlayLayer::get();

    // The input attached to the previous segment is applied at its boundary,
    // immediately before the next player-physics segment.
    if (layer && !pendingInputs.empty()) {
        s.activePhysicsTick = pendingTick;
        s.activeFraction = pendingFraction;
        s.activeSubstep = pendingSubstep;
        for (const auto& input : pendingInputs) {
            s.injecting = input.synthetic;
            layer->handleButton(input.down, input.button, !input.player2);
            s.injecting = false;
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
        ++s.renderedFrames;

        if (s.stepperEnabled && s.stepperPaused &&
            s.pendingAdvance == subbot::StepAdvance::None) {
            lastFrameTime = currentFrameTime;
            inputVector.clear();
            stepQueue.clear();
            pendingInputs.clear();
            firstFrame = true;
            skipUpdate = true;
            if (auto* layer = PlayLayer::get()) layer->m_queuedButtons.clear();
        }

        CCScheduler::update(dt);
    }
};

class $modify(SubbotGameLayer, GJBaseGameLayer) {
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
        double modifiedDelta = 0.0;

        if (s.stepperEnabled && s.stepperPaused) {
            if (s.pendingAdvance == subbot::StepAdvance::None) return 0.0;

            manualAdvance = true;
            if (s.pendingAdvance == subbot::StepAdvance::PhysicsTick) {
                // Feed exactly one vanilla 240 Hz quantum to GD. The CBF
                // splitter below subdivides the player update within that tick.
                const float timewarp = std::min(1.0f, layer->m_gameState.m_timeWarp);
                const float quantum = std::max(0.0001f, timewarp) / 240.0f;
                layer->m_extraDelta = quantum;
                currentFrameTime = lastFrameTime + quantum;
                modifiedDelta = GJBaseGameLayer::getModifiedDelta(0.0f);
            } else {
                modifiedDelta = GJBaseGameLayer::getModifiedDelta(dt);
            }
            s.pendingAdvance = subbot::StepAdvance::None;
            s.stepperPaused = true;
        } else {
            modifiedDelta = GJBaseGameLayer::getModifiedDelta(dt);
        }

        if (modifiedDelta <= 0.0) {
            skipUpdate = true;
            return modifiedDelta;
        }

        const auto count = calculateStepCount(
            modifiedDelta, layer->m_gameState.m_timeWarp);
        buildStepQueue(layer, count, manualAdvance);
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
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        auto& s = subbot::state();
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
        if (!stepQueue.empty() && !inputThisStep && !clickOnSteps)
            stepQueue.pop_front();

        if (skipUpdate || !layer || !inputThisStep || clickOnSteps ||
            !layer->m_player2) {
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
        const bool isDual = layer->m_gameState.m_isDualMode;
        const bool p1StartedOnGround = this->m_isOnGround;
        const bool p2StartedOnGround = p2->m_isOnGround;
        p1Position = this->getPosition();
        p2Position = p2->getPosition();

        const bool p1TouchingRings = this->m_touchingRings &&
            this->m_touchingRings->count() != 0;
        const bool p2TouchingRings = p2->m_touchingRings &&
            p2->m_touchingRings->count() != 0;

        const bool p1NotBuffering = p1StartedOnGround ||
            this->m_isDashing ||
            this->m_isDart || this->m_isBird || this->m_isShip || this->m_isSwing ||
            (this->m_isRobot && releaseThisStep) ||
            (p1TouchingRings && clickThisStep) ||
            (isDual && p2TouchingRings && clickThisStep);

        const bool p2NotBuffering = p2StartedOnGround ||
            p2->m_isDashing ||
            p2->m_isDart || p2->m_isBird || p2->m_isShip || p2->m_isSwing ||
            (p2->m_isRobot && releaseThisStep) ||
            (p2TouchingRings && clickThisStep) ||
            (isDual && p1TouchingRings && clickThisStep);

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

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        subbot::physics::reset();
        auto& s = subbot::state();
        s.timelineTick = 0;
        s.timelineTick = 0;
        s.activePhysicsTick = 0;
        s.activeFraction = 0.0;
        s.trail.clear();
        s.prediction.clear();
        s.hasPreviousTrajectorySample = false;

        if (s.cbfEnabled) {
            this->m_clickBetweenSteps = false;
            this->m_clickOnSteps = false;
        }

        // A dedicated, compact in-level button keeps the panel reachable on
        // touch devices without relying on keyboard shortcuts.
        const auto win = CCDirector::sharedDirector()->getWinSize();
        auto* hudMenu = CCMenu::create();
        auto* hudLabel = CCLabelBMFont::create("SB", "bigFont.fnt");
        if (hudMenu && hudLabel) {
            hudMenu->setPosition({0.f, 0.f});
            hudMenu->setID("subbot-hud-menu");
            hudLabel->setScale(0.55f);
            auto* hudButton = CCMenuItemSpriteExtra::create(
                hudLabel, this, menu_selector(SubbotPlayLayer::onSubbotButton)
            );
            if (hudButton) {
                hudButton->setID("open-subbot-panel");
                hudButton->setPosition({win.width - 34.f, win.height - 82.f});
                hudMenu->addChild(hudButton);
                this->addChild(hudMenu, 10000);
            }
        }
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        subbot::physics::reset();
        auto& s = subbot::state();
        s.activePhysicsTick = 0;
        s.activeFraction = 0.0;
        s.trail.clear();
        s.prediction.clear();
        s.hasPreviousTrajectorySample = false;
        s.playbackIndex = 0;
    }

    void update(float dt) {
        PlayLayer::update(dt);
        auto& s = subbot::state();

        auto* node = typeinfo_cast<CCDrawNode*>(this->getChildByID("subbot-trajectory"));
        if (!s.trajectoryEnabled || !m_player1 || dt <= 0.0f) {
            if (node) node->clear();
            s.trail.clear();
            s.prediction.clear();
            s.hasPreviousTrajectorySample = false;
            return;
        }

        if (!node) {
            node = CCDrawNode::create();
            if (!node) return;
            node->setID("subbot-trajectory");
            this->addChild(node, 1000);
        }

        const auto position = m_player1->getPosition();
        const double vy = m_player1->m_yVelocity;
        double vx = 0.0;
        double ay = 0.0;

        if (s.hasPreviousTrajectorySample) {
            const double sampleDt = std::max(1.0e-4, static_cast<double>(dt));
            vx = (position.x - s.previousTrajectorySample.position.x) / sampleDt;
            ay = (vy - s.previousTrajectorySample.verticalVelocity) / sampleDt;
            ay = std::clamp(ay, -3000.0, 3000.0);
        }

        s.trail.push_back(position);
        if (s.trail.size() > subbot::kMaxTrajectoryPoints)
            s.trail.erase(s.trail.begin());

        s.prediction.clear();
        constexpr int kPredictionSegments = 24;
        constexpr double kPredictionHorizon = 0.55;
        s.prediction.reserve(kPredictionSegments + 1);
        s.prediction.push_back(position);
        for (int i = 1; i <= kPredictionSegments; ++i) {
            const double t = kPredictionHorizon *
                static_cast<double>(i) / kPredictionSegments;
            s.prediction.push_back({
                static_cast<float>(position.x + vx * t),
                static_cast<float>(position.y + vy * t + 0.5 * ay * t * t)
            });
        }

        s.previousTrajectorySample = {position, vy};
        s.hasPreviousTrajectorySample = true;

        node->clear();
        for (std::size_t i = 1; i < s.trail.size(); ++i) {
            const float alpha = static_cast<float>(i) /
                static_cast<float>(s.trail.size());
            node->drawSegment(s.trail[i - 1], s.trail[i], 1.8f,
                ccc4f(0.1f, 0.85f, 1.0f, alpha));
        }

        // Amber projection: this is a local constant-acceleration estimate,
        // not a full collision/object-trigger simulation.
        for (std::size_t i = 1; i < s.prediction.size(); ++i) {
            const float alpha = 0.72f *
                (1.0f - static_cast<float>(i) /
                static_cast<float>(s.prediction.size()));
            node->drawSegment(s.prediction[i - 1], s.prediction[i], 1.35f,
                ccc4f(1.0f, 0.67f, 0.12f, alpha));
        }
    }
};

$on_mod(Loaded) {
    subbot::loadSettings();
    subbot::physics::reset();
    log::info("Subbot1 2.2091 Android physics pipeline loaded.");
}
