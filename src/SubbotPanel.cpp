#include "SubbotPanel.hpp"
#include "Runtime.hpp"
#include "SlcReplay.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

using namespace geode::prelude;

namespace subbot::physics {
void reset();
void beginBackstepHistory(PlayLayer*);
void clearBackstepHistory();
bool stepBackward(PlayLayer*);
}

bool SubbotPanel::init(float width, float height) {
    if (!Popup::init(width, height, "GJ_square01.png")) return false;
    setTitle("SUBBOT", "goldFont.fnt", 0.65f);

    const auto win = CCDirector::sharedDirector()->getWinSize();
    const bool compact = width < 500.f;
    const float centerX = width * 0.5f;
    m_fontScale = std::clamp(
        std::min(width / 720.f, height / 410.f) * 0.58f,
        0.25f, 0.52f
    );

    // A restrained dark surface and grouped controls, inspired by Silicate's
    // panel hierarchy while remaining native Cocos UI on Android.
    auto* surface = CCSprite::create("GJ_square01.png");
    if (surface) {
        const auto surfaceSize = surface->getContentSize();
        surface->setScaleX((width - 14.f) / surfaceSize.width);
        surface->setScaleY((height - 18.f) / surfaceSize.height);
        surface->setColor(ccc3(19, 25, 33));
        surface->setOpacity(238);
        surface->setPosition({centerX, height * 0.5f});
        m_mainLayer->addChild(surface, -1);
    }

    auto* heading = CCLabelBMFont::create("SUB-FPS", "bigFont.fnt");
    if (!heading) return false;
    heading->setScale(m_fontScale * 0.92f);
    heading->setPosition({centerX, height * 0.855f});
    m_mainLayer->addChild(heading, 5);

    const float inputWidth = width * (compact ? 0.54f : 0.38f);
    m_subFpsInput = geode::TextInput::create(inputWidth, "240");
    if (m_subFpsInput) {
        m_subFpsInput->setPosition({centerX, height * 0.775f});
        m_subFpsInput->setString(std::to_string(subbot::state().requestedSubFps));
        m_subFpsInput->setCommonFilter(geode::CommonFilter::Uint);
        m_subFpsInput->setNumericMode(true);
        m_subFpsInput->setMaxCharCount(20);
        m_subFpsInput->setFontScale(std::clamp(m_fontScale, 0.28f, 0.54f));

        // Android's soft keyboard does not always emit the Enter callback.
        // Persist each valid edit as it is typed, and again on submit/focus loss.
        m_subFpsInput->setCallback([this](std::string const& value) {
            onSubFpsChanged(value);
        });
        m_subFpsInput->setEnterCallback([this](std::string const& value) {
            onSubFpsChanged(value);
        });
        m_subFpsInput->setFocusCallback([this](geode::TextInput::FocusState state) {
            if (state == geode::TextInput::FocusState::Unfocused && m_subFpsInput)
                onSubFpsChanged(m_subFpsInput->getString());
        });
        m_mainLayer->addChild(m_subFpsInput, 20);
    }

    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    if (!m_statusLabel) return false;
    m_statusLabel->setScale(m_fontScale * 0.72f);
    m_statusLabel->setPosition({centerX, height * 0.675f});
    m_statusLabel->setWidth(width * 0.91f);
    m_statusLabel->setAlignment(kCCTextAlignmentCenter);
    m_mainLayer->addChild(m_statusLabel, 10);

    auto* menu = CCMenu::create();
    if (!menu) return false;
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu, 30);

    const float buttonHeight = height * (compact ? 0.064f : 0.088f);
    if (compact) {
        const float leftX = width * 0.275f;
        const float rightX = width * 0.725f;
        const std::array<float, 6> rows = {
            height * 0.565f, height * 0.485f, height * 0.405f,
            height * 0.325f, height * 0.245f, height * 0.165f
        };
        const float buttonWidth = width * 0.43f;

        addTextButton(menu, "RECORD", leftX, rows[0], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onRecord));
        addTextButton(menu, "STOP", rightX, rows[0], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStop));
        addTextButton(menu, "PLAY", leftX, rows[1], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onPlay));
        addTextButton(menu, "CBF", rightX, rows[1], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onToggleCBF));
        addTextButton(menu, "TRAJECTORY", leftX, rows[2], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onToggleTrajectory));
        addTextButton(menu, "STEPPER", rightX, rows[2], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onToggleStepper));
        addTextButton(menu, "STEP SUB", leftX, rows[3], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStepSubstep));
        addTextButton(menu, "STEP FRAME", rightX, rows[3], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStepFrame));
        addTextButton(menu, "STEP TICK", leftX, rows[4], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStepTick));
        addTextButton(menu, "BACK", rightX, rows[4], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onBackstep));
        addTextButton(menu, "PAUSE / RUN", leftX, rows[5], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onTogglePause));
        addTextButton(menu, "SAVE .SLC", rightX, rows[5], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onExportSlc));
    } else {
        const float leftX = width * 0.19f;
        const float middleX = width * 0.50f;
        const float rightX = width * 0.81f;
        const float buttonWidth = width * 0.285f;
        const std::array<float, 4> rows = {
            height * 0.535f, height * 0.405f,
            height * 0.275f, height * 0.145f
        };

        addTextButton(menu, "RECORD", leftX, rows[0], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onRecord));
        addTextButton(menu, "STOP", middleX, rows[0], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStop));
        addTextButton(menu, "PLAY", rightX, rows[0], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onPlay));
        addTextButton(menu, "CBF", leftX, rows[1], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onToggleCBF));
        addTextButton(menu, "TRAJECTORY", middleX, rows[1], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onToggleTrajectory));
        addTextButton(menu, "STEPPER", rightX, rows[1], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onToggleStepper));
        addTextButton(menu, "STEP SUB", leftX, rows[2], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStepSubstep));
        addTextButton(menu, "STEP FRAME", middleX, rows[2], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStepFrame));
        addTextButton(menu, "STEP TICK", rightX, rows[2], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onStepTick));
        addTextButton(menu, "BACK", leftX, rows[3], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onBackstep));
        addTextButton(menu, "PAUSE / RUN", middleX, rows[3], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onTogglePause));
        addTextButton(menu, "SAVE .SLC", rightX, rows[3], buttonWidth, buttonHeight,
            menu_selector(SubbotPanel::onExportSlc));
    }

    refreshStatus();
    return true;
}

SubbotPanel* SubbotPanel::create() {
    const auto win = CCDirector::sharedDirector()->getWinSize();
    const float width = std::clamp(win.width * 0.95f, 280.f, 720.f);
    const float height = std::clamp(win.height * 0.92f, 260.f, 650.f);
    auto* ret = new SubbotPanel();
    if (ret && ret->init(width, height)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

CCMenuItemSpriteExtra* SubbotPanel::addTextButton(
    CCMenu* menu,
    const char* text,
    float x,
    float y,
    float buttonWidth,
    float buttonHeight,
    SEL_MenuHandler callback
) {
    auto* background = CCSprite::create("GJ_square01.png");
    if (!background) return nullptr;
    const auto natural = background->getContentSize();
    if (natural.width > 0.f && natural.height > 0.f) {
        background->setScaleX(buttonWidth / natural.width);
        background->setScaleY(buttonHeight / natural.height);
    }
    background->setColor(ccc3(43, 56, 70));
    background->setOpacity(255);

    auto* label = CCLabelBMFont::create(text, "bigFont.fnt");
    if (!label) return nullptr;
    const float fit = (buttonWidth * 0.84f) /
        std::max(1.f, label->getContentSize().width);
    label->setScale(std::clamp(std::min(m_fontScale, fit), 0.18f, 0.48f));
    label->setPosition({natural.width * 0.5f, natural.height * 0.5f});
    background->addChild(label, 2);

    auto* item = CCMenuItemSpriteExtra::create(background, this, callback);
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
    const auto subdivisions = subbot::substepsPerPhysicsTick();
    const auto actualRate = static_cast<std::uint64_t>(240) * subdivisions;
    const auto status = fmt::format(
        "{}  |  CBF {}  |  TRAJ {}  |  STEP {}\\n"
        "EVENTS {}  |  TICK {}  |  SUB {} / {}\\n"
        "REQUEST {}  |  ACTUAL {}  |  {}",
        mode, s.cbfEnabled ? "ON" : "OFF",
        s.trajectoryEnabled ? "ON" : "OFF", stepper,
        s.macro.size(), s.displayedCursor.frame, s.displayedCursor.substep,
        subdivisions, s.requestedSubFps, actualRate,
        s.rateCapped ? "CAPPED FOR MOBILE" : "SLC V3 READY"
    );
    m_statusLabel->setString(status.c_str());
}

void SubbotPanel::onSubFpsChanged(std::string const& value) {
    std::uint64_t parsed = 0;
    if (!subbot::core::parseSubFps(value, parsed)) {
        if (m_statusLabel)
            m_statusLabel->setString("Enter a non-zero unsigned 64-bit value.");
        return;
    }

    auto& s = subbot::state();
    if (s.requestedSubFps != parsed) {
        s.requestedSubFps = parsed;
        s.stepperSubstepIndex = 0;
        s.pendingAdvance = subbot::StepAdvance::None;
        subbot::physics::reset();
        subbot::saveSettings();
    }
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
    if (s.recording) {
        subbot::stopRecording();
        std::string path, error;
        if (subbot::slc::saveV3ToModFolder(
                s.macro, subbot::substepsPerPhysicsTick(), &path, &error)) {
            Notification::create("Saved Subbot1.slc", NotificationIcon::Success)->show();
        } else {
            log::error("Unable to save SLC replay: {}", error);
        }
    }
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
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level before enabling the stepper.", "OK")->show();
        return;
    }

    s.stepperEnabled = !s.stepperEnabled;
    s.stepperPaused = s.stepperEnabled;
    s.pendingAdvance = subbot::StepAdvance::None;
    s.stepperSubstepIndex = 0;
    if (s.stepperEnabled) {
        subbot::physics::beginBackstepHistory(layer);
    } else {
        subbot::physics::clearBackstepHistory();
        subbot::physics::reset();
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

void SubbotPanel::onStepSubstep(CCObject*) {
    auto& s = subbot::state();
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level first.", "OK")->show();
        return;
    }
    if (!s.stepperEnabled) {
        s.stepperEnabled = true;
        subbot::physics::beginBackstepHistory(layer);
    }
    s.stepperPaused = true;
    s.pendingAdvance = subbot::StepAdvance::Substep;
    refreshStatus();
}

void SubbotPanel::onStepFrame(CCObject*) {
    auto& s = subbot::state();
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level first.", "OK")->show();
        return;
    }
    if (!s.stepperEnabled) {
        s.stepperEnabled = true;
        subbot::physics::beginBackstepHistory(layer);
    }
    s.stepperPaused = true;
    s.pendingAdvance = subbot::StepAdvance::Frame;
    refreshStatus();
}

void SubbotPanel::onStepTick(CCObject*) {
    auto& s = subbot::state();
    auto* layer = PlayLayer::get();
    if (!layer) {
        FLAlertLayer::create("Subbot1", "Enter a level first.", "OK")->show();
        return;
    }
    if (!s.stepperEnabled) {
        s.stepperEnabled = true;
        subbot::physics::beginBackstepHistory(layer);
    }
    s.stepperPaused = true;
    s.pendingAdvance = subbot::StepAdvance::PhysicsTick;
    refreshStatus();
}

void SubbotPanel::onBackstep(CCObject*) {
    auto* layer = PlayLayer::get();
    if (!subbot::physics::stepBackward(layer)) {
        FLAlertLayer::create(
            "Subbot1",
            "No earlier saved state. Enable the stepper and advance at least once.",
            "OK"
        )->show();
    }
    refreshStatus();
}

void SubbotPanel::onExportSlc(CCObject*) {
    const auto& s = subbot::state();
    std::string path, error;
    if (!subbot::slc::saveV3ToModFolder(
            s.macro, subbot::substepsPerPhysicsTick(), &path, &error)) {
        FLAlertLayer::create("SLC export failed", error.c_str(), "OK")->show();
        return;
    }

    geode::utils::file::openFolder(geode::Mod::get()->getSaveDir());
    FLAlertLayer::create(
        "SLC exported",
        fmt::format("Saved compatible SLC3 replay to:\\n{}", path).c_str(),
        "OK"
    )->show();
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
