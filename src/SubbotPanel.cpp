#include "SubbotPanel.hpp"
#include "Runtime.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <subbot/core/Substep.hpp>

#include <algorithm>
#include <cstdint>
#include <string>

using namespace geode::prelude;

namespace subbot::physics {
void reset();
}

bool SubbotPanel::init(float width, float height) {
    if (!Popup::init(width, height, "GJ_square01.png")) return false;
    setTitle("SUBBOT1", "goldFont.fnt", 0.7f);

    const float centerX = width * 0.5f;
    const float side = width * 0.31f;
    m_fontScale = std::clamp(width / 760.f, 0.30f, 0.54f);

    auto* menu = CCMenu::create();
    if (!menu) return false;
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu, 20);

    auto* title = CCLabelBMFont::create("SUB-FPS", "bigFont.fnt");
    if (!title) return false;
    title->setScale(m_fontScale * 0.9f);
    title->setPosition({centerX, height * 0.88f});
    m_mainLayer->addChild(title);

    m_subFpsInput = geode::TextInput::create(width * 0.62f, "240");
    if (m_subFpsInput) {
        m_subFpsInput->setPosition({centerX, height * 0.79f});
        m_subFpsInput->setString(std::to_string(subbot::state().requestedSubFps));
        m_subFpsInput->setCommonFilter(geode::CommonFilter::Uint);
        m_subFpsInput->setNumericMode(true);
        m_subFpsInput->setMaxCharCount(20);
        m_subFpsInput->setFontScale(std::clamp(m_fontScale, 0.40f, 0.65f));
        m_subFpsInput->setEnterCallback([this](std::string const& value) {
            onSubFpsChanged(value);
        });
        m_mainLayer->addChild(m_subFpsInput, 20);
    }

    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    if (!m_statusLabel) return false;
    m_statusLabel->setScale(m_fontScale * 0.67f);
    m_statusLabel->setPosition({centerX, height * 0.68f});
    m_statusLabel->setWidth(width * 0.90f);
    m_statusLabel->setAlignment(kCCTextAlignmentCenter);
    m_mainLayer->addChild(m_statusLabel);

    const float row1 = height * 0.56f;
    const float row2 = height * 0.46f;
    const float row3 = height * 0.36f;
    const float row4 = height * 0.26f;
    const float row5 = height * 0.16f;
    const float row6 = height * 0.08f;

    addTextButton(menu, "RECORD", centerX - side, row1,
        menu_selector(SubbotPanel::onRecord));
    addTextButton(menu, "STOP", centerX, row1,
        menu_selector(SubbotPanel::onStop));
    addTextButton(menu, "PLAY", centerX + side, row1,
        menu_selector(SubbotPanel::onPlay));

    addTextButton(menu, "STEPPER", centerX - side * 0.55f, row2,
        menu_selector(SubbotPanel::onToggleStepper));
    addTextButton(menu, "PAUSE / RUN", centerX + side * 0.55f, row2,
        menu_selector(SubbotPanel::onTogglePause));

    addTextButton(menu, "CURSOR -TICK", centerX - side * 0.55f, row3,
        menu_selector(SubbotPanel::onCursorBack));
    addTextButton(menu, "CURSOR +TICK", centerX + side * 0.55f, row3,
        menu_selector(SubbotPanel::onCursorForward));

    addTextButton(menu, "CURSOR -SUB", centerX - side * 0.55f, row4,
        menu_selector(SubbotPanel::onCursorSubBack));
    addTextButton(menu, "CURSOR +SUB", centerX + side * 0.55f, row4,
        menu_selector(SubbotPanel::onCursorSubForward));

    addTextButton(menu, "STEP FRAME", centerX - side * 0.55f, row5,
        menu_selector(SubbotPanel::onStepFrame));
    addTextButton(menu, "STEP TICK", centerX + side * 0.55f, row5,
        menu_selector(SubbotPanel::onStepTick));

    addTextButton(menu, "CBF", centerX - side * 0.55f, row6,
        menu_selector(SubbotPanel::onToggleCBF));
    addTextButton(menu, "TRAJECTORY", centerX + side * 0.55f, row6,
        menu_selector(SubbotPanel::onToggleTrajectory));

    refreshStatus();
    return true;
}

SubbotPanel* SubbotPanel::create() {
    const auto win = CCDirector::sharedDirector()->getWinSize();
    const float width = std::clamp(win.width * 0.94f, 230.f, 560.f);
    const float height = std::clamp(win.height * 0.90f, 330.f, 680.f);
    auto* ret = new SubbotPanel();
    if (ret && ret->init(width, height)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

CCMenuItemSpriteExtra* SubbotPanel::addTextButton(
    CCMenu* menu, const char* text, float x, float y, SEL_MenuHandler callback
) {
    auto* label = CCLabelBMFont::create(text, "bigFont.fnt");
    if (!label) return nullptr;
    label->setScale(m_fontScale);
    auto* item = CCMenuItemSpriteExtra::create(label, this, callback);
    if (!item) return nullptr;
    item->setPosition({x, y});
    menu->addChild(item);
    return item;
}

void SubbotPanel::refreshStatus() {
    if (!m_statusLabel) return;
    const auto& s = subbot::state();
    const std::string mode = s.recording ? "REC" : (s.playing ? "PLAY" : "IDLE");
    const std::string stepper = !s.stepperEnabled ? "OFF" :
        (s.stepperPaused ? "PAUSED" : "RUNNING");
    const auto status = fmt::format(
        "{} | CBF {} | TRAJ {} | STEP {}\n"
        "MACRO {} | FRAME {} | SUBSTEP {}\n"
        "REQUEST {} | EXEC {} / TICK{}",
        mode, s.cbfEnabled ? "ON" : "OFF",
        s.trajectoryEnabled ? "ON" : "OFF", stepper,
        s.macro.size(), s.displayedCursor.frame, s.displayedCursor.substep,
        s.requestedSubFps, subbot::substepsPerPhysicsTick(),
        s.rateCapped ? " (CAPPED)" : ""
    );
    m_statusLabel->setString(status.c_str());
}

void SubbotPanel::onSubFpsChanged(std::string const& value) {
    std::uint64_t parsed = 0;
    if (!subbot::core::parseSubFps(value, parsed)) {
        m_statusLabel->setString("Enter a non-zero uint64 value.");
        return;
    }
    subbot::state().requestedSubFps = parsed;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onRecord(CCObject*) {
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level first.", "OK")->show();
        return;
    }
    subbot::startRecording(subbot::state().timelineTick);
    refreshStatus();
}

void SubbotPanel::onStop(CCObject*) {
    auto& s = subbot::state();
    if (s.recording) subbot::stopRecording();
    s.playing = false;
    refreshStatus();
}

void SubbotPanel::onPlay(CCObject*) {
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level first.", "OK")->show();
        return;
    }
    subbot::startPlayback(subbot::state().timelineTick);
    if (!subbot::state().playing)
        FLAlertLayer::create("Subbot1", "No macro saved. Record a run first.", "OK")->show();
    refreshStatus();
}

void SubbotPanel::onToggleCBF(CCObject*) {
    auto& s = subbot::state();
    s.cbfEnabled = !s.cbfEnabled;
    if (auto* layer = PlayLayer::get()) {
        // Drop commands timestamped under the previous mode. The queue is
        // rebuilt on the next update so toggling CBF cannot replay stale taps.
        layer->m_queuedButtons.clear();
        if (s.cbfEnabled) {
            layer->m_clickBetweenSteps = false;
            layer->m_clickOnSteps = false;
        }
    }
    subbot::physics::reset();
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onToggleTrajectory(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryEnabled = !s.trajectoryEnabled;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onToggleStepper(CCObject*) {
    auto& s = subbot::state();
    if (!PlayLayer::get()) {
        FLAlertLayer::create("Subbot1", "Enter a level before enabling the stepper.", "OK")->show();
        return;
    }

    s.stepperEnabled = !s.stepperEnabled;
    s.stepperPaused = s.stepperEnabled;
    s.pendingAdvance = subbot::StepAdvance::None;
    if (!s.stepperEnabled) {
        s.stepperPaused = false;
        s.pendingAdvance = subbot::StepAdvance::None;
    }
    refreshStatus();
}

void SubbotPanel::onTogglePause(CCObject*) {
    auto& s = subbot::state();
    if (!s.stepperEnabled) {
        FLAlertLayer::create("Subbot1", "Enable STEPPER first.", "OK")->show();
        return;
    }

    s.pendingAdvance = subbot::StepAdvance::None;
    s.stepperPaused = !s.stepperPaused;
    refreshStatus();
}

void SubbotPanel::onStepFrame(CCObject*) {
    auto& s = subbot::state();
    if (!s.stepperEnabled || !s.stepperPaused) {
        FLAlertLayer::create("Subbot1", "Pause the game with STEPPER enabled first.", "OK")->show();
        return;
    }
    s.pendingAdvance = subbot::StepAdvance::Frame;
    refreshStatus();
}

void SubbotPanel::onStepTick(CCObject*) {
    auto& s = subbot::state();
    if (!s.stepperEnabled || !s.stepperPaused) {
        FLAlertLayer::create("Subbot1", "Pause the game with STEPPER enabled first.", "OK")->show();
        return;
    }
    s.pendingAdvance = subbot::StepAdvance::PhysicsTick;
    refreshStatus();
}

void SubbotPanel::onCursorBack(CCObject*) {
    auto& s = subbot::state();
    if (s.displayedCursor.frame > 0) --s.displayedCursor.frame;
    s.displayedCursor.substep = 0;
    refreshStatus();
}

void SubbotPanel::onCursorForward(CCObject*) {
    auto& s = subbot::state();
    if (s.displayedCursor.frame != UINT64_MAX) ++s.displayedCursor.frame;
    s.displayedCursor.substep = 0;
    refreshStatus();
}

void SubbotPanel::onCursorSubBack(CCObject*) {
    auto& s = subbot::state();
    const auto count = static_cast<std::uint64_t>(subbot::substepsPerPhysicsTick());
    if (s.displayedCursor.substep >= count) s.displayedCursor.substep = count - 1;
    (void)subbot::core::retreat(s.displayedCursor, 1, count);
    refreshStatus();
}

void SubbotPanel::onCursorSubForward(CCObject*) {
    auto& s = subbot::state();
    const auto count = static_cast<std::uint64_t>(subbot::substepsPerPhysicsTick());
    if (s.displayedCursor.substep >= count) s.displayedCursor.substep = count - 1;
    (void)subbot::core::advance(s.displayedCursor, 1, count);
    refreshStatus();
}
