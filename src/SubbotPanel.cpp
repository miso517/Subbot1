#include "SubbotPanel.hpp"
#include "Runtime.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <subbot/core/Substep.hpp>

#include <algorithm>
#include <cstdint>
#include <string>

using namespace geode::prelude;

bool SubbotPanel::init(float width, float height) {
    if (!Popup::init(width, height, "GJ_square01.png")) return false;

    setTitle("SUBBOT1", "goldFont.fnt", 0.7f);
    const float centerX = width * 0.5f;
    const float side = width * 0.31f;
    m_fontScale = std::clamp(width / 780.0f, 0.38f, 0.62f);

    auto* menu = CCMenu::create();
    if (!menu) return false;
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu, 20);

    auto* title = CCLabelBMFont::create("SUB-FPS", "bigFont.fnt");
    title->setScale(m_fontScale * 0.9f);
    title->setPosition({centerX, height * 0.78f});
    m_mainLayer->addChild(title);

    m_subFpsInput = geode::TextInput::create(width * 0.58f, "240");
    if (m_subFpsInput) {
        m_subFpsInput->setPosition({centerX, height * 0.67f});
        m_subFpsInput->setString(std::to_string(subbot::state().requestedSubFps));
        m_subFpsInput->setCommonFilter(geode::CommonFilter::Uint);
        m_subFpsInput->setNumericMode(true);
        m_subFpsInput->setMaxCharCount(20);
        m_subFpsInput->setFontScale(std::clamp(m_fontScale, 0.45f, 0.7f));
        m_subFpsInput->setEnterCallback([this](std::string const& value) {
            this->onSubFpsChanged(value);
        });
        m_mainLayer->addChild(m_subFpsInput, 20);
    }

    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_statusLabel->setScale(m_fontScale * 0.72f);
    m_statusLabel->setPosition({centerX, height * 0.52f});
    m_statusLabel->setWidth(width * 0.86f);
    m_mainLayer->addChild(m_statusLabel);

    const float row1 = height * 0.37f;
    const float row2 = height * 0.20f;
    addTextButton(menu, "RECORD", centerX - side, row1, menu_selector(SubbotPanel::onRecord));
    addTextButton(menu, "STOP", centerX, row1, menu_selector(SubbotPanel::onStop));
    addTextButton(menu, "PLAY", centerX + side, row1, menu_selector(SubbotPanel::onPlay));
    addTextButton(menu, "CBF TOGGLE", centerX - side * 0.55f, row2, menu_selector(SubbotPanel::onToggleCBF));
    addTextButton(menu, "TRAJ TOGGLE", centerX + side * 0.55f, row2, menu_selector(SubbotPanel::onToggleTrajectory));

    refreshStatus();
    return true;
}

SubbotPanel* SubbotPanel::create() {
    const auto win = CCDirector::sharedDirector()->getWinSize();
    const float width = std::clamp(win.width * 0.92f, 280.f, 540.f);
    const float height = std::clamp(win.height * 0.72f, 250.f, 410.f);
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
    const auto status = fmt::format(
        "{} | CBF {} | TRAJ {} | INPUTS {} | {} SUBSTEPS/TICK{}",
        mode, s.cbfEnabled ? "ON" : "OFF",
        s.trajectoryEnabled ? "ON" : "OFF", s.macro.size(),
        subbot::substepsPerPhysicsTick(), s.rateCapped ? " CAPPED" : ""
    );
    m_statusLabel->setString(status.c_str());
}

void SubbotPanel::onSubFpsChanged(std::string const& value) {
    std::uint64_t parsed = 0;
    if (!subbot::core::parseSubFps(value, parsed)) {
        m_statusLabel->setString("Use a non-zero uint64 number");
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
    subbot::startRecording(static_cast<std::uint64_t>(std::max(0, layer->m_currentStep)));
    refreshStatus();
}

void SubbotPanel::onStop(CCObject*) {
    subbot::stopRecording();
    refreshStatus();
}

void SubbotPanel::onPlay(CCObject*) {
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level first.", "OK")->show();
        return;
    }
    subbot::startPlayback(static_cast<std::uint64_t>(std::max(0, layer->m_currentStep)));
    if (!subbot::state().playing) {
        FLAlertLayer::create("Subbot1", "No macro saved. Record a run first.", "OK")->show();
    }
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
