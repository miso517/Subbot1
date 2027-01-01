#pragma once

#include <Geode/Geode.hpp>
#include <subbot/core/FrameStepper.hpp>
#include <subbot/core/Substep.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace subbot {

struct MacroEvent {
    std::uint64_t tick = 0;
    double fraction = 0.0;
    int button = 1;
    bool player2 = false;
    bool down = false;
};

enum class StepAdvance : std::uint8_t {
    None,
    Substep,
    Frame,
    PhysicsTick
};

struct TrajectorySample {
    cocos2d::CCPoint position{};
    double verticalVelocity = 0.0;
};

struct Runtime {
    // Full unsigned 64-bit Sub-FPS range; the stepper advances one subdivision on demand.
    std::uint64_t requestedSubFps = 240;
    bool cbfEnabled = true;
    bool trajectoryEnabled = true;
    bool trajectoryTrailEnabled = true;
    double trajectoryLength = 0.55;
    double trajectoryWidth = 2.2;

    bool recording = false;
    bool playing = false;
    bool injecting = false;

    bool stepperEnabled = false;
    bool stepperPaused = true;
    StepAdvance pendingAdvance = StepAdvance::None;
    // Manual advances are queued so rapid taps and hold-repeat never collapse
    // into a single pending flag before the next GD scheduler update.
    std::deque<StepAdvance> advanceQueue;
    std::uint32_t holdRepeatRate = 30; // base actions per second at 1x
    std::uint32_t holdRepeatMultiplier = 1; // 1x, 2x, 4x, 8x, or 12x
    std::uint32_t holdRepeatDelayMs = 500;

    // Number of consecutive manual substeps being processed in this render
    // update. The player hook consumes the burst in distinct dt slices.
    std::uint32_t manualSubstepBurst = 1;

    bool hitboxesEnabled = true;
    bool objectHitboxesEnabled = true;
    bool hitboxTrailEnabled = false;
    // Index of the next requested subdivision inside the current 240 Hz tick.
    std::uint64_t stepperSubstepIndex = 0;

    // Monotonic queue-tick timeline independent of GD's command index.
    // GD advances its command index in units that do not match one queue tick.
    std::uint64_t timelineTick = 0;
    std::uint64_t recordStartStep = 0;
    std::uint64_t playbackStartStep = 0;
    std::size_t playbackIndex = 0;

    std::uint64_t activePhysicsTick = 0;
    double activeFraction = 0.0;
    std::uint64_t activeSubstep = 0;

    std::vector<MacroEvent> macro;
    std::vector<cocos2d::CCPoint> trail;
    std::vector<cocos2d::CCPoint> prediction;
    TrajectorySample previousTrajectorySample{};
    bool hasPreviousTrajectorySample = false;

    core::FrameSubstep displayedCursor{};
    std::uint64_t renderedFrames = 0;
    std::uint64_t executedSubsteps = 0;
};

inline Runtime& state() {
    static Runtime value;
    return value;
}

inline void clearAdvanceQueue() {
    auto& s = state();
    s.advanceQueue.clear();
    s.pendingAdvance = StepAdvance::None;
}

inline void queueAdvance(StepAdvance advance) {
    if (advance == StepAdvance::None) return;
    auto& s = state();
    // Bound queued work if a very high repeat rate is held while the game is
    // backgrounded or the render thread stalls.
    if (s.advanceQueue.size() < 2) s.advanceQueue.push_back(advance);
    s.pendingAdvance = s.advanceQueue.empty() ? StepAdvance::None : s.advanceQueue.front();
}

struct AdvanceBatch {
    StepAdvance advance = StepAdvance::None;
    std::uint32_t count = 0;
};

inline AdvanceBatch takeAdvanceBatch(std::uint32_t maxCount = 12) {
    auto& s = state();
    if (s.advanceQueue.empty()) {
        s.pendingAdvance = StepAdvance::None;
        return {};
    }

    AdvanceBatch batch{};
    batch.advance = s.advanceQueue.front();
    maxCount = std::clamp<std::uint32_t>(maxCount, 1, 12);
    while (!s.advanceQueue.empty() && batch.count < maxCount &&
           s.advanceQueue.front() == batch.advance) {
        s.advanceQueue.pop_front();
        ++batch.count;
    }
    s.pendingAdvance = s.advanceQueue.empty()
        ? StepAdvance::None : s.advanceQueue.front();
    return batch;
}

inline StepAdvance takeAdvance() {
    return takeAdvanceBatch(1).advance;
}

inline constexpr std::uint64_t kBasePhysicsRate = 240;
inline constexpr std::size_t kMaxMacroEvents = 500000;
inline constexpr std::size_t kMaxTrajectoryPoints = 96;

// One simulated 240 Hz physics tick is divided into ceil(SubFPS / 240)
// subdivisions. The full count is never expanded into a queue: each manual
// advance executes only the requested next subdivision.
inline std::uint64_t substepsPerPhysicsTick() {
    const auto rate = state().requestedSubFps;
    const auto whole = rate / kBasePhysicsRate;
    const auto rounded = whole + static_cast<std::uint64_t>(rate % kBasePhysicsRate != 0);
    return std::max<std::uint64_t>(1, rounded);
}

inline bool parseUnsigned(std::string_view value, std::uint64_t& out) {
    if (value.empty()) return false;
    std::uint64_t parsed = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed, 10);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) return false;
    out = parsed;
    return true;
}

inline void loadSettings() {
    auto* mod = geode::Mod::get();
    auto& s = state();

    const auto savedRate = mod->getSavedValue<std::string>("subfps", "240");
    std::uint64_t parsedRate = 240;
    if (core::parseSubFps(savedRate, parsedRate)) s.requestedSubFps = parsedRate;

    s.cbfEnabled = mod->getSavedValue<bool>("cbf-enabled", true);
    s.trajectoryEnabled = mod->getSavedValue<bool>("trajectory-enabled", true);
    s.trajectoryTrailEnabled = mod->getSavedValue<bool>("trajectory-trail-enabled", true);
    s.trajectoryLength = std::clamp(
        mod->getSavedValue<double>("trajectory-length", 0.55), 0.05, 5.0
    );
    s.trajectoryWidth = std::clamp(
        mod->getSavedValue<double>("trajectory-width", 2.2), 0.5, 8.0
    );
    s.holdRepeatRate = std::clamp<std::uint32_t>(
        mod->getSavedValue<std::uint32_t>("stepper-hold-rate", 30), 1, 240
    );
    s.holdRepeatMultiplier = mod->getSavedValue<std::uint32_t>(
        "stepper-hold-multiplier", 1
    );
    switch (s.holdRepeatMultiplier) {
        case 1: case 2: case 4: case 8: case 12: break;
        default: s.holdRepeatMultiplier = 1; break;
    }
    s.manualSubstepBurst = 1;
    s.holdRepeatDelayMs = std::clamp<std::uint32_t>(
        mod->getSavedValue<std::uint32_t>("stepper-hold-delay-ms", 500), 0, 2000
    );
    s.hitboxesEnabled = mod->getSavedValue<bool>("hitboxes-enabled", true);
    s.objectHitboxesEnabled = mod->getSavedValue<bool>("object-hitboxes-enabled", true);
    s.hitboxTrailEnabled = mod->getSavedValue<bool>("hitbox-trail-enabled", false);

    const auto savedMacro = mod->getSavedValue<std::string>("macro-data", "");
    s.macro.clear();
    std::size_t start = 0;

    while (start < savedMacro.size() && s.macro.size() < kMaxMacroEvents) {
        const auto end = savedMacro.find('\n', start);
        const auto lineEnd = end == std::string::npos ? savedMacro.size() : end;
        const auto line = std::string_view(savedMacro).substr(start, lineEnd - start);

        std::array<std::string_view, 5> fields{};
        std::size_t fieldCount = 0;
        std::size_t fieldStart = 0;
        for (std::size_t i = 0; i <= line.size() && fieldCount < fields.size(); ++i) {
            if (i == line.size() || line[i] == ',') {
                fields[fieldCount++] = line.substr(fieldStart, i - fieldStart);
                fieldStart = i + 1;
            }
        }

        MacroEvent event{};
        std::uint64_t player2 = 0;
        std::uint64_t down = 0;
        bool valid = false;

        // Backward-compatible reader for the previous four-column format:
        // tick,button,player2,down. New format adds a fractional tick.
        if (fieldCount == 4) {
            std::uint64_t buttonValue = 0;
            // Parse booleans without aliasing or narrowing surprises.
            std::uint64_t p2Value = 0, downValue = 0;
            valid = parseUnsigned(fields[0], event.tick) &&
                parseUnsigned(fields[1], buttonValue) &&
                parseUnsigned(fields[2], p2Value) &&
                parseUnsigned(fields[3], downValue);
            if (valid && buttonValue <= 3) {
                event.button = static_cast<int>(buttonValue);
                player2 = p2Value;
                down = downValue;
                event.fraction = 0.0;
            } else valid = false;
        } else if (fieldCount == 5) {
            std::uint64_t buttonValue = 0, p2Value = 0, downValue = 0;
            const auto fractionResult = std::from_chars(
                fields[1].data(), fields[1].data() + fields[1].size(), event.fraction
            );
            valid = parseUnsigned(fields[0], event.tick) &&
                fractionResult.ec == std::errc{} &&
                fractionResult.ptr == fields[1].data() + fields[1].size() &&
                parseUnsigned(fields[2], buttonValue) &&
                parseUnsigned(fields[3], p2Value) &&
                parseUnsigned(fields[4], downValue);
            if (valid && buttonValue <= 3 && event.fraction >= 0.0 &&
                event.fraction <= 1.0) {
                event.button = static_cast<int>(buttonValue);
                player2 = p2Value;
                down = downValue;
            } else valid = false;
        }

        if (valid && event.button >= 1 && event.button <= 3 &&
            player2 <= 1 && down <= 1) {
            event.player2 = player2 != 0;
            event.down = down != 0;
            s.macro.push_back(event);
        }

        start = lineEnd + 1;
    }

    std::stable_sort(s.macro.begin(), s.macro.end(), [](const auto& a, const auto& b) {
        return a.tick < b.tick || (a.tick == b.tick && a.fraction < b.fraction);
    });
}

inline void saveSettings() {
    auto* mod = geode::Mod::get();
    auto& s = state();
    mod->setSavedValue("subfps", std::to_string(s.requestedSubFps));
    mod->setSavedValue("cbf-enabled", s.cbfEnabled);
    mod->setSavedValue("trajectory-enabled", s.trajectoryEnabled);
    mod->setSavedValue("trajectory-trail-enabled", s.trajectoryTrailEnabled);
    mod->setSavedValue("trajectory-length", s.trajectoryLength);
    mod->setSavedValue("trajectory-width", s.trajectoryWidth);
    mod->setSavedValue("stepper-hold-rate", s.holdRepeatRate);
    mod->setSavedValue("stepper-hold-multiplier", s.holdRepeatMultiplier);
    mod->setSavedValue("stepper-hold-delay-ms", s.holdRepeatDelayMs);
    mod->setSavedValue("hitboxes-enabled", s.hitboxesEnabled);
    mod->setSavedValue("object-hitboxes-enabled", s.objectHitboxesEnabled);
    mod->setSavedValue("hitbox-trail-enabled", s.hitboxTrailEnabled);
}

inline void saveMacro() {
    std::string serialized;
    serialized.reserve(state().macro.size() * 32);
    for (const auto& event : state().macro) {
        serialized += std::to_string(event.tick) + ",";
        serialized += std::to_string(event.fraction) + ",";
        serialized += std::to_string(event.button) + ",";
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
    if (s.macro.empty()) loadSettings();
    s.playbackStartStep = currentStep;
    s.playbackIndex = 0;
    s.playing = !s.macro.empty();
}

inline std::uint64_t relativeStep(int currentStep, std::uint64_t startStep) {
    if (currentStep < 0) return 0;
    const auto step = static_cast<std::uint64_t>(currentStep);
    return step >= startStep ? step - startStep : 0;
}

} // namespace subbot
