#include "SubbotPanel.hpp"
#include "Runtime.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <subbot/core/Substep.hpp>

#include <algorithm>
#include <cstdint>
#include <string>

using namespace geode::prelude;

bool SubbotPanel::init(float width, float height) {
    return Popup<>::initAnchored(width, height, "GJ_square01.png");
}

SubbotPanel* SubbotPanel::create() {
    const auto win = CCDirector::sharedDirector()->getWinSize();

    // Scale the panel against the logical device size. It stays usable in both
    // portrait and landscape and never assumes a desktop 16:9 canvas.
    const float width = std::clamp(win.width * 0.92f, 280.0f, 540.0f);
    const float height = std::clamp(win.height * 0.72f, 250.0f, 410.0f);

    auto* ret = new SubbotPanel();
    if (ret && ret->init(width, height)) {
        ret->autorelease();
        return ret;
    }

    delete ret;
    return nullptr;
}

bool SubbotPanel::setup() {
    setTitle("SUBBOT1", "goldFont.fnt", 0.7f);

    const float width = m_size.width;
    const float height = m_size.height;
    const float centerX = width * 0.5f;
    const float side = width * 0.32f;

    m_fontScale = std::clamp(width / 780.0f, 0.38f, 0.62f);

    auto* menu = CCMenu::create();
    if (!menu) return false;
    menu->setPosition({0.0f, 0.0f});
    m_mainLayer->addChild(menu, 20);

    auto* title = CCLabelBMFont::create("SUB-FPS (1 - UINT64 MAX)", "bigFont.fnt");
    title->setScale(m_fontScale * 0.9f);
    title->setPosition({centerX, height * 0.79f});
    m_mainLayer->addChild(title);

    m_subFpsInput = geode::TextInput::create(width * 0.56f, "240");
    if (m_subFpsInput) {
        m_subFpsInput->setPosition({centerX, height * 0.68f});
        m_subFpsInput->setString(std::to_string(subbot::state().requestedSubFps));
        m_subFpsInput->setCommonFilter(geode::CommonFilter::Uint);
        m_subFpsInput->setNumericMode(true);
        m_subFpsInput->setMaxCharCount(20);
        m_subFpsInput->setFontScale(std::clamp(m_fontScale * 1.05f, 0.48f, 0.72f));
        m_subFpsInput->setCallback([this](std::string const& value) {
            this->onSubFpsChanged(value);
        });
        m_mainLayer->addChild(m_subFpsInput, 20);
    }

    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_statusLabel->setScale(m_fontScale * 0.75f);
    m_statusLabel->setPosition({centerX, height * 0.54f});
    m_statusLabel->setWidth(width * 0.86f);
    m_mainLayer->addChild(m_statusLabel);

    const float row1 = height * 0.41f;
    const float row2 = height * 0.27f;
    const float row3 = height * 0.12f;

    addTextButton(menu, "RECORD", centerX - side, row1, menu_selector(SubbotPanel::onRecord));
    addTextButton(menu, "STOP", centerX, row1, menu_selector(SubbotPanel::onStop));
    addTextButton(menu, "PLAY", centerX + side, row1, menu_selector(SubbotPanel::onPlay));

    addTextButton(menu, "BACK", centerX - side, row2, menu_selector(SubbotPanel::onBack));
    addTextButton(menu, "PAUSE", centerX, row2, menu_selector(SubbotPanel::onPause));
    addTextButton(menu, "STEP +1", centerX + side, row2, menu_selector(SubbotPanel::onStep));

    addTextButton(menu, "CBF", centerX - side * 0.55f, row3, menu_selector(SubbotPanel::onToggleCBF));
    addTextButton(menu, "TRAJECTORY", centerX + side * 0.55f, row3, menu_selector(SubbotPanel::onToggleTrajectory));

    refreshStatus();
    return true;
}

CCMenuItemSpriteExtra* SubbotPanel::addTextButton(
    CCMenu* menu,
    const char* text,
    float x,
    float y,
    SEL_MenuHandler callback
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
    std::string mode = s.recording ? "REC" : (s.playing ? "PLAY" : "IDLE");
    std::string status = fmt::format(
        "{} | CBF {} | TRAJ {} | INPUTS {} | {} SUBSTEPS/TICK{}",
        mode,
        s.cbfEnabled ? "ON" : "OFF",
        s.trajectoryEnabled ? "ON" : "OFF",
        s.macro.size(),
        subbot::substepsPerPhysicsTick(),
        s.rateCapped ? " (CAPPED)" : ""
    );
    m_statusLabel->setString(status.c_str());
}

void SubbotPanel::onSubFpsChanged(std::string const& value) {
    std::uint64_t parsed = 0;
    if (!subbot::core::parseSubFps(value, parsed)) {
        if (m_statusLabel) m_statusLabel->setString("Enter a non-zero uint64 number");
        return;
    }

    subbot::state().requestedSubFps = parsed;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onRecord(CCObject*) {
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level before recording a macro.", "OK")->show();
        return;
    }

    subbot::startRecording(layer->m_currentStep > 0
        ? static_cast<std::uint64_t>(layer->m_currentStep)
        : 0);
    refreshStatus();
}

void SubbotPanel::onStop(CCObject*) {
    subbot::stopRecording();
    refreshStatus();
}

void SubbotPanel::onPlay(CCObject*) {
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level before playing a macro.", "OK")->show();
        return;
    }

    subbot::startPlayback(layer->m_currentStep > 0
        ? static_cast<std::uint64_t>(layer->m_currentStep)
        : 0);
    if (!subbot::state().playing) {
        FLAlertLayer::create("Subbot1", "No saved inputs yet. Record a run first.", "OK")->show();
    }
    refreshStatus();
}

void SubbotPanel::onPause(CCObject*) {
    auto& s = subbot::state();
    s.paused = !s.paused;
    s.stepTokens = 0;
    refreshStatus();
}

void SubbotPanel::onStep(CCObject*) {
    auto& s = subbot::state();
    s.paused = true;
    if (s.stepTokens < 1000000) ++s.stepTokens;
    refreshStatus();
}

void SubbotPanel::onBack(CCObject*) {
    auto* layer = PlayLayer::get();
    auto& s = subbot::state();

    if (!layer || s.macro.empty()) {
        FLAlertLayer::create("Subbot1", "BACK needs a recorded macro and an active level.", "OK")->show();
        return;
    }

    if (s.recordStartStep != 0) {
        FLAlertLayer::create(
            "Subbot1",
            "To rewind with deterministic macro replay, start recording at the beginning of the level.",
            "OK"
        )->show();
        return;
    }

    const auto now = layer->m_currentStep > 0
        ? static_cast<std::uint64_t>(layer->m_currentStep)
        : 0;
    const auto target = now > 0 ? now - 1 : 0;

    layer->resetLevel();
    s.playbackStartStep = 0;
    s.playbackStopStep = target;
    s.playbackIndex = 0;
    s.playing = true;
    s.recording = false;
    s.paused = false;
    s.stepTokens = 0;
    refreshStatus();
}

void SubbotPanel::onToggleCBF(CCObject*) {
    auto& s = subbot::state();
    s.cbfEnabled = !s.cbfEnabled;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onToggleTrajectory(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryEnabled = !s.trajectoryEnabled;
    subbot::saveSettings();
    refreshStatus();
}
