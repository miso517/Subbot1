#include "SubbotImGui.hpp"

#include "Runtime.hpp"
#include "SlcReplay.hpp"
#include "xyzbot/Bridge.hpp"
#include "trajectory/Simulator.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <imgui-cocos.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

using namespace geode::prelude;

namespace subbot::physics {
void reset();
void beginBackstepHistory(PlayLayer*);
void clearBackstepHistory();
bool stepBackward(PlayLayer*);
bool startSeek(PlayLayer*, std::uint64_t targetTick, std::uint64_t targetSubstep);
void cancelSeek();
}

namespace subbot::ui {
namespace {

bool g_panelOpen = false;
float g_lastScale = 1.0f;
float g_lastDeviceScale = 0.0f;
PlayLayer* g_seekLayer = nullptr;
bool g_seekFieldsDirty = false;
std::uint64_t g_seekTargetTick = 0;
std::uint64_t g_seekTargetSubstep = 0;
std::string g_notice;
float g_noticeTimer = 0.0f;
std::vector<std::string> g_xyzMacroNames;
int g_xyzMacroIndex = -1;
char g_xyzExportName[96] = "Subbot1 CBF";

struct HoldState {
    bool active = false;
    double heldSeconds = 0.0;
    double repeatRemainder = 0.0;
    int lastSeenFrame = -1;
};
std::array<HoldState, 4> g_holdStates{};

constexpr std::array<std::uint32_t, 9> kHoldMultipliers = {
    1, 2, 4, 8, 12, 24, 32, 64, 128
};

void notify(std::string message) {
    g_notice = std::move(message);
    g_noticeTimer = 3.5f;
}

bool requireLevel(PlayLayer* layer) {
    if (layer) return true;
    notify("Open a level before using this control.");
    return false;
}

void enableStepper(PlayLayer* layer) {
    auto& s = subbot::state();
    if (!layer) return;
    if (!s.stepperEnabled) {
        s.stepperEnabled = true;
        subbot::physics::beginBackstepHistory(layer);
    }
    s.stepperPaused = true;
}

void dispatchStep(subbot::StepAdvance advance) {
    auto* layer = PlayLayer::get();
    if (!requireLevel(layer)) return;
    enableStepper(layer);
    subbot::queueAdvance(advance);
}

void dispatchBackstep() {
    auto* layer = PlayLayer::get();
    if (!requireLevel(layer)) return;
    enableStepper(layer);
    if (!subbot::physics::stepBackward(layer))
        notify("No earlier checkpoint snapshot is available.");
}

void holdButton(const char* label, ImVec2 size, int slot,
                subbot::StepAdvance advance, bool backstep = false) {
    const bool clicked = ImGui::Button(label, size);
    const bool activated = ImGui::IsItemActivated();
    const bool active = ImGui::IsItemActive();
    auto& hold = g_holdStates[static_cast<std::size_t>(slot)];
    hold.lastSeenFrame = ImGui::GetFrameCount();

    auto dispatch = [&] {
        if (backstep) dispatchBackstep();
        else dispatchStep(advance);
    };

    if (activated || (clicked && !hold.active)) {
        hold.active = true;
        hold.heldSeconds = 0.0;
        hold.repeatRemainder = 0.0;
        dispatch();
    }

    if (active && hold.active) {
        const double dt = std::clamp(
            static_cast<double>(ImGui::GetIO().DeltaTime), 0.0, 0.25
        );
        const double previousHeld = hold.heldSeconds;
        hold.heldSeconds += dt;

        const auto& settings = subbot::state();
        const double delay = std::clamp(
            static_cast<double>(settings.holdRepeatDelayMs) / 1000.0,
            0.0, 2.0
        );
        if (hold.heldSeconds > delay) {
            const double repeatWindow =
                hold.heldSeconds - std::max(previousHeld, delay);
            hold.repeatRemainder += std::max(0.0, repeatWindow);

            const double requestedRate =
                static_cast<double>(settings.holdRepeatRate) *
                static_cast<double>(settings.holdRepeatMultiplier);
            // CCScheduler drains at most 96 extra passes after its normal
            // update. Match that exact budget at the current frame time.
            const double frameBudget = 96.0 / std::max(1.0e-3, dt);
            const double effectiveRate = std::max(
                1.0, std::min(requestedRate, frameBudget)
            );
            const double interval = 1.0 / effectiveRate;
            const auto repeats = static_cast<std::uint32_t>(
                std::min(96.0, std::floor(hold.repeatRemainder / interval))
            );
            hold.repeatRemainder -= static_cast<double>(repeats) * interval;
            for (std::uint32_t i = 0; i < repeats; ++i) dispatch();
        }
    } else if (hold.active) {
        hold = {};
    }
}

void pruneHoldStates() {
    const int frame = ImGui::GetFrameCount();
    for (auto& state : g_holdStates) {
        if (state.active && state.lastSeenFrame != frame) state = {};
    }
}

void exportSLC() {
    const auto& s = subbot::state();
    std::string path;
    std::string error;
    if (!subbot::slc::saveV3ToModFolder(
            s.macro, subbot::substepsPerPhysicsTick(), &path, &error)) {
        notify("SLC export failed: " + error);
        return;
    }
    notify("Saved Subbot1.slc to the Geode mod save folder.");
}

void drawMacroTab(PlayLayer* layer) {
    auto& s = subbot::state();
    ImGui::Text("INPUT MACRO");
    ImGui::TextDisabled("Records native press/release edges on the physics timeline.");
    ImGui::Spacing();

    ImGui::BeginDisabled(!layer);
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float buttonWidth = (ImGui::GetContentRegionAvail().x - spacing * 2.0f) / 3.0f;
    if (ImGui::Button(s.recording ? "RECORDING..." : "RECORD", ImVec2(buttonWidth, 42.0f)) &&
        !s.recording) {
        subbot::startRecording(s.timelineTick);
        notify("Macro recording started.");
    }
    ImGui::SameLine();
    if (ImGui::Button("STOP", ImVec2(buttonWidth, 42.0f))) {
        if (s.recording) {
            subbot::stopRecording();
            notify("Macro recording stopped and saved.");
        } else {
            s.playing = false;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("PLAY", ImVec2(buttonWidth, 42.0f))) {
        subbot::startPlayback(s.timelineTick);
        if (s.playing) notify("Macro playback started.");
        else notify("No macro events saved yet.");
    }

    const float secondWidth = (ImGui::GetContentRegionAvail().x - spacing) / 2.0f;
    if (ImGui::Button("EXPORT .SLC", ImVec2(secondWidth, 38.0f))) exportSLC();
    ImGui::SameLine();
    if (ImGui::Button("STOP PLAYBACK", ImVec2(secondWidth, 38.0f)))
        s.playing = false;
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Events: %zu", s.macro.size());
    ImGui::Text("Timeline tick: %llu",
        static_cast<unsigned long long>(s.timelineTick));
    ImGui::Text("Cursor: %llu : %llu",
        static_cast<unsigned long long>(s.displayedCursor.frame),
        static_cast<unsigned long long>(s.displayedCursor.substep));

    ImGui::Spacing();
    ImGui::SeparatorText("XYZBOT CORE  /  CBF MACROS");
    ImGui::TextDisabled("XYZ4 stores the click's fractional position inside each physics tick.");
    if (ImGui::Button("REFRESH .XYZ LIST")) {
        g_xyzMacroNames = subbot::xyzbot::listMacros();
        if (g_xyzMacroIndex >= static_cast<int>(g_xyzMacroNames.size()))
            g_xyzMacroIndex = -1;
    }
    ImGui::SameLine();
    if (ImGui::Button("OPEN .XYZ FOLDER"))
        geode::utils::file::openFolder(geode::Mod::get()->getSaveDir() / "macros");

    const char* selectedName =
        g_xyzMacroIndex >= 0 && g_xyzMacroIndex < static_cast<int>(g_xyzMacroNames.size())
            ? g_xyzMacroNames[static_cast<std::size_t>(g_xyzMacroIndex)].c_str()
            : "(select a saved xyzBot macro)";
    if (ImGui::BeginCombo("Saved xyzBot macro", selectedName)) {
        for (int i = 0; i < static_cast<int>(g_xyzMacroNames.size()); ++i) {
            const bool selected = i == g_xyzMacroIndex;
            if (ImGui::Selectable(g_xyzMacroNames[static_cast<std::size_t>(i)].c_str(), selected))
                g_xyzMacroIndex = i;
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("IMPORT SELECTED .XYZ", ImVec2(-1.0f, 34.0f))) {
        if (g_xyzMacroIndex < 0 || g_xyzMacroIndex >= static_cast<int>(g_xyzMacroNames.size())) {
            notify("Select a saved .xyz macro first.");
        } else {
            std::string error;
            if (subbot::xyzbot::importNamed(
                    g_xyzMacroNames[static_cast<std::size_t>(g_xyzMacroIndex)], &error)) {
                notify("Imported xyzBot macro with CBF timing preserved.");
            } else {
                notify("xyzBot import failed: " + error);
            }
        }
    }
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("XYZ export name", g_xyzExportName, sizeof(g_xyzExportName));
    if (ImGui::Button("EXPORT CURRENT MACRO AS .XYZ4", ImVec2(-1.0f, 34.0f))) {
        std::string savedName, error;
        if (subbot::xyzbot::exportNamed(g_xyzExportName, &savedName, &error))
            notify("Saved " + savedName + ".xyz with CBF fractions.");
        else
            notify("xyzBot export failed: " + error);
    }

    if (ImGui::Button("OPEN SAVE FOLDER", ImVec2(-1.0f, 36.0f)))
        geode::utils::file::openFolder(geode::Mod::get()->getSaveDir());
}

void drawSubstepSearcher(PlayLayer* layer) {
    auto& s = subbot::state();
    ImGui::Spacing();
    ImGui::SeparatorText("SUBSTEP SEARCH");
    ImGui::TextDisabled("Fast-forward real 2.2091 physics. Recording/playback stops during the search.");

    if (!layer) {
        ImGui::TextDisabled("Enter a level to search physics substeps.");
        return;
    }

    if (g_seekLayer != layer) {
        g_seekLayer = layer;
        g_seekFieldsDirty = false;
    }
    if (!g_seekFieldsDirty) {
        g_seekTargetTick = s.timelineTick;
        g_seekTargetSubstep = s.stepperSubstepIndex;
    }

    const auto divisions = subbot::substepsPerPhysicsTick();
    ImGui::Text("Current cursor: %llu : %llu",
        static_cast<unsigned long long>(s.timelineTick),
        static_cast<unsigned long long>(s.stepperSubstepIndex));

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float inputWidth = (ImGui::GetContentRegionAvail().x - spacing) * 0.5f;
    ImGui::SetNextItemWidth(inputWidth);
    if (ImGui::InputScalar("Target tick", ImGuiDataType_U64, &g_seekTargetTick))
        g_seekFieldsDirty = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(inputWidth);
    if (ImGui::InputScalar("Substep", ImGuiDataType_U64, &g_seekTargetSubstep))
        g_seekFieldsDirty = true;

    ImGui::TextDisabled("Valid substep range: 0 to %llu",
        static_cast<unsigned long long>(divisions - 1));
    if (ImGui::Button("SIMULATE TO TARGET", ImVec2(-1.0f, 32.0f))) {
        if (g_seekTargetSubstep >= divisions) {
            notify("Substep is outside the current Sub-FPS range.");
        } else {
            const bool exact = subbot::physics::startSeek(
                layer, g_seekTargetTick, g_seekTargetSubstep
            );
            if (!exact) {
                notify("Target is older than the retained checkpoint history.");
            } else if (s.seekActive) {
                notify("Fast simulation started. The game will stop at the target cursor.");
            } else {
                notify("Physics cursor moved to the requested substep.");
            }
        }
    }
}

void drawStepperTab(PlayLayer* layer) {
    auto& s = subbot::state();
    ImGui::Text("PHYSICS STEPPER");
    ImGui::TextDisabled("Manual advances are independent physics-boundary passes.");
    ImGui::Spacing();

    bool enabled = s.stepperEnabled;
    if (ImGui::Checkbox("Enable stepper", &enabled)) {
        if (enabled && layer) {
            s.stepperEnabled = true;
            s.stepperPaused = true;
            subbot::physics::beginBackstepHistory(layer);
        } else if (!enabled) {
            s.stepperEnabled = false;
            s.stepperPaused = true;
            subbot::clearAdvanceQueue();
            s.stepperSubstepIndex = 0;
            subbot::physics::clearBackstepHistory();
            subbot::physics::reset();
        } else {
            notify("Open a level before enabling the stepper.");
        }
    }
    ImGui::SameLine();
    bool paused = s.stepperPaused;
    ImGui::BeginDisabled(!s.stepperEnabled);
    if (ImGui::Checkbox("Paused", &paused)) {
        s.stepperPaused = paused;
        if (paused) subbot::clearAdvanceQueue();
    }
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::SeparatorText("SUB-FPS");
    std::uint64_t requestedSubFps = s.requestedSubFps;
    if (ImGui::InputScalar("Sub-FPS", ImGuiDataType_U64, &requestedSubFps)) {
        if (requestedSubFps == 0) requestedSubFps = 1;
        if (requestedSubFps != s.requestedSubFps) {
            s.requestedSubFps = requestedSubFps;
            s.stepperSubstepIndex = 0;
            subbot::clearAdvanceQueue();
            subbot::physics::reset();
            subbot::trajectory::simulator().invalidate();
            subbot::saveSettings();
        }
    }
    ImGui::Text("Subdivisions per 240 Hz physics tick: %llu",
        static_cast<unsigned long long>(subbot::substepsPerPhysicsTick()));

    ImGui::Spacing();
    ImGui::SeparatorText("HOLD-TO-REPEAT SPEED");
    ImGui::Text("Current multiplier: %ux", s.holdRepeatMultiplier);
    ImGui::TextDisabled("Repeat requests are capped to the scheduler's 96-pass frame budget.");
    {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float available = ImGui::GetContentRegionAvail().x;
        const float buttonWidth = (available - spacing * 4.0f) / 5.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 4.0f));
        for (std::size_t i = 0; i < kHoldMultipliers.size(); ++i) {
            const auto value = kHoldMultipliers[i];
            const bool selected = s.holdRepeatMultiplier == value;
            if (selected) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.42f, 0.39f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.10f, 0.54f, 0.49f, 1.0f));
            }
            ImGui::PushID(static_cast<int>(value));
            char label[16];
            std::snprintf(label, sizeof(label), "%ux", value);
            if (ImGui::Button(label, ImVec2(buttonWidth, 28.0f))) {
                s.holdRepeatMultiplier = value;
                subbot::saveSettings();
            }
            ImGui::PopID();
            if (selected) ImGui::PopStyleColor(2);
            if ((i + 1) % 5 != 0) ImGui::SameLine();
        }
        ImGui::PopStyleVar();
    }

    int baseRate = static_cast<int>(s.holdRepeatRate);
    if (ImGui::SliderInt("Base repeat rate", &baseRate, 1, 240)) {
        s.holdRepeatRate = static_cast<std::uint32_t>(baseRate);
        subbot::saveSettings();
    }
    int delay = static_cast<int>(s.holdRepeatDelayMs);
    if (ImGui::SliderInt("Hold delay (ms)", &delay, 0, 2000)) {
        s.holdRepeatDelayMs = static_cast<std::uint32_t>(delay);
        subbot::saveSettings();
    }
    ImGui::Text("Requested repeat rate: %u actions/sec",
        s.holdRepeatRate * s.holdRepeatMultiplier);

    ImGui::Spacing();
    ImGui::SeparatorText("MANUAL PHYSICS");
    {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float width = (ImGui::GetContentRegionAvail().x - spacing * 3.0f) / 4.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 4.0f));
        ImGui::BeginDisabled(!layer);
        holdButton("SUBSTEP", ImVec2(width, 32.0f), 0,
            subbot::StepAdvance::Substep);
        ImGui::SameLine();
        holdButton("FRAME", ImVec2(width, 32.0f), 1,
            subbot::StepAdvance::Frame);
        ImGui::SameLine();
        holdButton("TICK", ImVec2(width, 32.0f), 2,
            subbot::StepAdvance::PhysicsTick);
        ImGui::SameLine();
        holdButton("BACK", ImVec2(width, 32.0f), 3,
            subbot::StepAdvance::None, true);
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
    }

    ImGui::Text("Queued advances: %zu", s.advanceQueue.size());
    if (s.seekActive) {
        ImGui::TextColored(ImVec4(0.22f, 0.88f, 0.72f, 1.0f),
            "SIMULATING  %llu : %llu  ->  %llu : %llu",
            static_cast<unsigned long long>(s.timelineTick),
            static_cast<unsigned long long>(s.stepperSubstepIndex),
            static_cast<unsigned long long>(s.seekTargetTick),
            static_cast<unsigned long long>(s.seekTargetSubstep));
        if (ImGui::SmallButton("CANCEL SEEK"))
            subbot::physics::cancelSeek();
    } else {
        if (s.seekInterrupted) {
            ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.34f, 1.0f),
                "Seek stopped because the attempt ended before the target.");
        }
        drawSubstepSearcher(layer);
    }

    ImGui::Text("Next substep: %llu / %llu",
        static_cast<unsigned long long>(s.stepperSubstepIndex),
        static_cast<unsigned long long>(subbot::substepsPerPhysicsTick()));
}

void drawVisualsTab() {
    auto& s = subbot::state();
    ImGui::Text("LIVE HITBOX OVERLAY");
    ImGui::TextDisabled("Player and object hitboxes redraw every level update.");
    ImGui::Spacing();

    bool playerHitboxes = s.hitboxesEnabled;
    if (ImGui::Checkbox("Player hitboxes", &playerHitboxes)) {
        s.hitboxesEnabled = playerHitboxes;
        if (!playerHitboxes) s.hitboxTrailEnabled = false;
        subbot::saveSettings();
    }
    bool objectHitboxes = s.objectHitboxesEnabled;
    if (ImGui::Checkbox("Level object hitboxes", &objectHitboxes)) {
        s.objectHitboxesEnabled = objectHitboxes;
        subbot::saveSettings();
    }
    bool trail = s.hitboxTrailEnabled;
    if (ImGui::Checkbox("Player hitbox trail", &trail)) {
        s.hitboxTrailEnabled = trail;
        if (trail) s.hitboxesEnabled = true;
        subbot::saveSettings();
    }

    ImGui::Spacing();
    ImGui::SeparatorText("CBF INPUT TIMING");
    bool cbf = s.cbfEnabled;
    if (ImGui::Checkbox("Click Between Frames", &cbf)) {
        s.cbfEnabled = cbf;
        if (auto* layer = PlayLayer::get()) {
            layer->m_queuedButtons.clear();
            if (cbf) {
                layer->m_clickBetweenSteps = false;
                layer->m_clickOnSteps = false;
            }
        }
        subbot::physics::reset();
        subbot::saveSettings();
    }
    ImGui::TextDisabled("Do not run another CBF implementation at the same time.");
}

void drawTrajectoryTab(PlayLayer* layer) {
    auto& s = subbot::state();
    ImGui::Text("COLLISION-AWARE PREDICTION");
    ImGui::TextDisabled("Hidden PlayerObject clones simulate the next physics interval.");
    ImGui::Spacing();

    bool enabled = s.trajectoryEnabled;
    if (ImGui::Checkbox("Show trajectory", &enabled)) {
        s.trajectoryEnabled = enabled;
        s.trail.clear();
        s.prediction.clear();
        s.hasPreviousTrajectorySample = false;
        subbot::trajectory::simulator().invalidate();
        subbot::saveSettings();
    }
    bool trail = s.trajectoryTrailEnabled;
    if (ImGui::Checkbox("Show live player trail", &trail)) {
        s.trajectoryTrailEnabled = trail;
        if (!trail) s.trail.clear();
        subbot::saveSettings();
    }

    float length = static_cast<float>(s.trajectoryLength);
    if (ImGui::SliderFloat("Prediction length (seconds)", &length, 0.05f, 5.0f, "%.2f s")) {
        s.trajectoryLength = static_cast<double>(length);
        subbot::trajectory::simulator().invalidate();
        subbot::saveSettings();
    }
    float width = static_cast<float>(s.trajectoryWidth);
    if (ImGui::SliderFloat("Line width", &width, 0.5f, 8.0f, "%.1f px")) {
        s.trajectoryWidth = static_cast<double>(width);
        subbot::trajectory::simulator().invalidate();
        subbot::saveSettings();
    }

    const auto pathCount = subbot::trajectory::simulator().paths().size();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Simulator: %s",
        subbot::trajectory::simulator().isInitialized() ? "initialized" : "not initialized");
    ImGui::Text("Rendered prediction paths: %zu", pathCount);
    if (!s.trajectoryEnabled) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
            "Trajectory is disabled.");
    } else if (!layer) {
        ImGui::TextDisabled("Enter a level to start prediction.");
    } else if (pathCount == 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.34f, 1.0f),
            "No prediction paths yet. Check the Geode log for simulator initialization.");
    } else {
        ImGui::TextColored(ImVec4(0.36f, 0.92f, 0.72f, 1.0f),
            "Prediction paths are being generated.");
    }

    if (ImGui::Button("REBUILD PREDICTION", ImVec2(-1.0f, 38.0f)))
        subbot::trajectory::simulator().invalidate();
}

void drawDisplayTab() {
    auto& s = subbot::state();
    ImGui::Text("DISPLAY & SCALE");
    ImGui::TextDisabled("Adaptive scale follows the device's logical screen size.");
    bool adaptive = s.uiAdaptiveScale;
    if (ImGui::Checkbox("Adaptive UI scaling", &adaptive)) {
        s.uiAdaptiveScale = adaptive;
        subbot::saveSettings();
    }

    float scale = s.uiScale;
    if (ImGui::SliderFloat("UI scale", &scale, 0.65f, 1.60f, "%.2fx")) {
        s.uiScale = std::clamp(scale, 0.65f, 1.60f);
        subbot::saveSettings();
    }

    if (ImGui::Button("RESET UI SCALE", ImVec2(-1.0f, 30.0f))) {
        s.uiAdaptiveScale = true;
        s.uiScale = 1.0f;
        subbot::saveSettings();
    }
    ImGui::Separator();
    ImGui::TextDisabled("Sharp-corner layout. The compact in-level dock stays available when minimized.");
}

void drawMiniDock(PlayLayer* layer, float scale) {
    const auto display = ImGui::GetIO().DisplaySize;
    const float width = std::min(display.x - 16.0f, 620.0f * scale);
    const float height = 88.0f * scale;
    ImGui::SetNextWindowPos(
        ImVec2(8.0f, display.y - height - 8.0f),
        ImGuiCond_Always
    );
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.92f);

    const auto flags = ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##subbot-mini-dock", nullptr, flags)) {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float available = ImGui::GetContentRegionAvail().x;
        const float buttonWidth = (available - spacing * 3.0f) / 4.0f;
        const ImVec2 buttonSize(buttonWidth, 25.0f * scale);

        if (ImGui::Button("SUBBOT", buttonSize))
            g_panelOpen = true;
        ImGui::SameLine();

        ImGui::BeginDisabled(!layer);
        holdButton("SUBSTEP", buttonSize, 0,
            subbot::StepAdvance::Substep);
        ImGui::SameLine();
        holdButton("FRAME", buttonSize, 1,
            subbot::StepAdvance::Frame);
        ImGui::SameLine();
        holdButton("TICK", buttonSize, 2,
            subbot::StepAdvance::PhysicsTick);

        auto& s = subbot::state();
        const float thirdWidth = (available - spacing * 2.0f) / 3.0f;
        const ImVec2 thirdSize(thirdWidth, 25.0f * scale);
        if (ImGui::Button(s.stepperEnabled ? "STEPPER ON" : "STEPPER OFF", thirdSize)) {
            if (s.stepperEnabled) {
                s.stepperEnabled = false;
                s.stepperPaused = true;
                subbot::clearAdvanceQueue();
                s.stepperSubstepIndex = 0;
                subbot::physics::clearBackstepHistory();
                subbot::physics::reset();
            } else {
                enableStepper(layer);
                notify("Stepper enabled and paused.");
            }
        }
        ImGui::SameLine();
        holdButton("BACK", thirdSize, 3,
            subbot::StepAdvance::None, true);
        ImGui::SameLine();
        if (ImGui::Button(s.hitboxesEnabled ? "HITBOX ON" : "HITBOX OFF", thirdSize)) {
            s.hitboxesEnabled = !s.hitboxesEnabled;
            if (!s.hitboxesEnabled) s.hitboxTrailEnabled = false;
            subbot::saveSettings();
        }
        ImGui::EndDisabled();
    }
    ImGui::End();
}

void drawPanel(PlayLayer* layer, float scale) {
    const auto display = ImGui::GetIO().DisplaySize;
    const float width = std::min(760.0f * scale, display.x * 0.96f);
    const float height = std::min(820.0f * scale, display.y * 0.92f);
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.97f);

    const auto flags = ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("SUBBOT  /  PRECISION TOOLKIT", &g_panelOpen, flags)) {
        auto& s = subbot::state();
        ImGui::TextColored(ImVec4(0.38f, 0.84f, 1.0f, 1.0f), "SUBBOT");
        ImGui::SameLine();
        ImGui::TextDisabled("GEOMETRY DASH 2.2091  |  GEODE 6.1.0");
        ImGui::SameLine();
        if (ImGui::Button("MINIMIZE")) g_panelOpen = false;

        const char* mode = s.recording ? "RECORDING" :
            (s.playing ? "PLAYBACK" : "IDLE");
        ImGui::Text("MODE  %s   |   STEPPER  %s   |   CBF  %s",
            mode, s.stepperEnabled ? (s.stepperPaused ? "PAUSED" : "RUNNING") : "OFF",
            s.cbfEnabled ? "ON" : "OFF");
        ImGui::Separator();

        if (ImGui::BeginTabBar("##subbot-tabs")) {
            if (ImGui::BeginTabItem("BOT")) {
                drawMacroTab(layer);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("STEPPER")) {
                drawStepperTab(layer);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("VISUALS")) {
                drawVisualsTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("TRAJECTORY")) {
                drawTrajectoryTab(layer);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("DISPLAY")) {
                drawDisplayTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        if (!layer) {
            ImGui::Spacing();
            if (LevelEditorLayer::get()) {
                ImGui::TextColored(ImVec4(0.22f, 0.78f, 0.74f, 1.0f),
                    "EDITOR MODE");
                ImGui::TextDisabled("Playtest the level to activate live physics, trajectory, and hitbox overlays.");
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.70f, 0.33f, 1.0f),
                    "Enter a level to use physics, macro, and prediction controls.");
            }
        }
    }
    ImGui::End();

    if (g_noticeTimer > 0.0f) {
        g_noticeTimer = std::max(0.0f, g_noticeTimer - ImGui::GetIO().DeltaTime);
        ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, 12.0f * scale),
            ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.92f);
        if (ImGui::Begin("##subbot-toast", nullptr,
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextUnformatted(g_notice.c_str());
        }
        ImGui::End();
    }
}

float deviceScale();

float logicalAdaptiveScale() {
    auto* director = CCDirector::sharedDirector();
    if (!director) return 1.0f;
    const auto size = director->getWinSize();
    const float shortSide = std::min(size.width, size.height);
    return shortSide > 0.0f
        ? std::clamp(shortSide / 360.0f, 0.75f, 1.25f)
        : 1.0f;
}

void draw() {
    auto& io = ImGui::GetIO();
    const float backendScale = deviceScale();
    if (std::abs(backendScale - g_lastDeviceScale) > 0.02f) {
        ImGuiCocos::setFrameScale(backendScale);
        g_lastDeviceScale = backendScale;
    }

    const auto& settings = subbot::state();
    const float autoScale = settings.uiAdaptiveScale ? logicalAdaptiveScale() : 1.0f;
    const float scale = std::clamp(autoScale * settings.uiScale, 0.65f, 1.80f);
    if (std::abs(scale - g_lastScale) > 0.005f) {
        ImGui::GetStyle().ScaleAllSizes(scale / g_lastScale);
        io.FontGlobalScale = scale;
        g_lastScale = scale;
    }

    auto* layer = PlayLayer::get();
    // A visible full panel must receive the first touch even when the previous
    // frame's mouse position was outside the window. In compact mode, let
    // gameplay touches pass through everywhere except ImGui-owned controls.
    ImGuiCocos::get().setInputMode(g_panelOpen
        ? ImGuiCocos::InputMode::Blocking
        : ImGuiCocos::InputMode::Default);
    if (g_panelOpen) drawPanel(layer, scale);
    else if (layer || LevelEditorLayer::get()) drawMiniDock(layer, scale);
    pruneHoldStates();
}

float deviceScale() {
#if defined(GEODE_IS_MOBILE)
    auto* director = CCDirector::sharedDirector();
    auto* view = director ? director->getOpenGLView() : nullptr;
    if (!view) return 1.0f;
    const auto frame = view->getFrameSize();
    const float shortSide = std::min(frame.width, frame.height);
    return shortSide > 0.0f
        ? std::clamp(shortSide / 400.0f, 1.0f, 6.0f)
        : 1.0f;
#else
    return 1.0f;
#endif
}

void setupStyle() {
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.WindowPadding = ImVec2(11.0f, 9.0f);
    style.FramePadding = ImVec2(7.0f, 5.0f);
    style.ItemSpacing = ImVec2(6.0f, 5.0f);
    style.ItemInnerSpacing = ImVec2(5.0f, 4.0f);
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.025f, 0.040f, 0.060f, 0.98f);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.040f, 0.060f, 0.082f, 0.96f);
    style.Colors[ImGuiCol_Border] = ImVec4(0.16f, 0.29f, 0.38f, 0.90f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.055f, 0.085f, 0.11f, 1.0f);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.075f, 0.16f, 0.20f, 1.0f);
    style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.07f, 0.22f, 0.24f, 1.0f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.055f, 0.13f, 0.17f, 1.0f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.07f, 0.22f, 0.27f, 1.0f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.06f, 0.34f, 0.31f, 1.0f);
    style.Colors[ImGuiCol_Header] = ImVec4(0.07f, 0.24f, 0.34f, 1.0f);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.10f, 0.34f, 0.46f, 1.0f);
    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.12f, 0.42f, 0.54f, 1.0f);
    style.Colors[ImGuiCol_Tab] = ImVec4(0.055f, 0.13f, 0.20f, 1.0f);
    style.Colors[ImGuiCol_TabHovered] = ImVec4(0.11f, 0.34f, 0.47f, 1.0f);
    style.Colors[ImGuiCol_TabSelected] = ImVec4(0.09f, 0.29f, 0.40f, 1.0f);
    style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.18f, 0.72f, 0.74f, 1.0f);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(0.28f, 0.86f, 0.70f, 1.0f);
    style.Colors[ImGuiCol_Text] = ImVec4(0.88f, 0.93f, 0.98f, 1.0f);
    style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.62f, 0.72f, 1.0f);
}

} // namespace

void initialize() {
    g_lastDeviceScale = deviceScale();
    ImGuiCocos::setFrameScale(g_lastDeviceScale);
    ImGuiCocos::get()
        .setup([] { setupStyle(); })
        .draw([] { draw(); });
    ImGuiCocos::get().setInputMode(ImGuiCocos::InputMode::Blocking);
}

void open() {
    g_panelOpen = true;
    if (ImGuiCocos::get().isInitialized())
        ImGuiCocos::get().setVisible(true);
}

} // namespace subbot::ui
