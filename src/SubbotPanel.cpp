#include "SubbotPanel.hpp"
#include "Runtime.hpp"
#include "SlcReplay.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>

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

namespace {
geode::NineSlice* makeGlassPanel(
    cocos2d::CCSize size,
    cocos2d::ccColor3B tint,
    GLubyte opacity,
    float inset = 10.f
) {
    auto* panel = geode::NineSlice::create(
        "GJ_square01.png",
        cocos2d::CCRect{},
        {inset, inset, inset, inset}
    );
    if (!panel) return nullptr;
    panel->setContentSize(size);
    panel->setColor(tint);
    panel->setOpacity(opacity);
    return panel;
}

void addGloss(cocos2d::CCNode* parent, float width, float height, float alpha = 24.f) {
    if (!parent) return;
    auto* shine = cocos2d::CCLayerColor::create(
        ccc4(225, 242, 255, static_cast<GLubyte>(alpha)),
        std::max(1.f, width - 10.f),
        std::max(2.f, height * 0.27f)
    );
    if (!shine) return;
    shine->setPosition({5.f, height * 0.65f});
    parent->addChild(shine, 3);
}
}

bool SubbotPanel::init(float width, float height) {
    if (!Popup::init(width, height, "GJ_square01.png")) return false;
    setTitle("SUBBOT", "goldFont.fnt", 0.66f);

    const auto win = CCDirector::sharedDirector()->getWinSize();
    const bool compact = width < 500.f && height > width * 1.05f;
    m_fontScale = std::clamp(
        std::min(width / 690.f, height / 500.f) * 0.66f,
        0.24f, 0.50f
    );

    // Main glass surface: nine-slice keeps the corners crisp as the popup
    // adapts to phones, tablets, and landscape aspect ratios.
    auto* surface = makeGlassPanel(
        {width - 10.f, height - 10.f},
        ccc3(17, 28, 43),
        226,
        16.f
    );
    if (!surface) return false;
    surface->setPosition({width * 0.5f, height * 0.5f});
    m_mainLayer->addChild(surface, -5);
    addGloss(surface, width - 10.f, height - 10.f, 16.f);

    // Fine inner highlight gives the panel its glass edge without scaling
    // bitmap corners or stretching text.
    auto* edge = CCDrawNode::create();
    if (edge) {
        const float left = 8.f;
        const float right = width - 18.f;
        const float bottom = 8.f;
        const float top = height - 18.f;
        const ccColor4F edgeColor = ccc4f(0.68f, 0.84f, 1.f, 0.34f);
        edge->drawSegment({left, bottom}, {right, bottom}, 0.7f, edgeColor);
        edge->drawSegment({left, top}, {right, top}, 0.7f, edgeColor);
        edge->drawSegment({left, bottom}, {left, top}, 0.7f, edgeColor);
        edge->drawSegment({right, bottom}, {right, top}, 0.7f, edgeColor);
        m_mainLayer->addChild(edge, 4);
    }

    const float centerX = width * 0.5f;
    auto* heading = CCLabelBMFont::create("SUB-FPS", "bigFont.fnt");
    if (!heading) return false;
    heading->setScale(m_fontScale * 1.02f);
    heading->setColor(ccc3(220, 238, 255));
    heading->setPosition({centerX, height * 0.875f});
    m_mainLayer->addChild(heading, 10);

    const float inputWidth = std::min(width * 0.56f, 360.f);
    const float inputHeight = std::clamp(height * 0.052f, 24.f, 36.f);
    auto* inputGlass = makeGlassPanel(
        {inputWidth + 14.f, inputHeight + 7.f},
        ccc3(25, 43, 62),
        218,
        9.f
    );
    if (inputGlass) {
        inputGlass->setPosition({centerX, height * 0.775f});
        m_mainLayer->addChild(inputGlass, 7);
        addGloss(inputGlass, inputWidth + 14.f, inputHeight + 7.f, 22.f);
    }

    m_subFpsInput = geode::TextInput::create(inputWidth, "240");
    if (m_subFpsInput) {
        m_subFpsInput->setPosition({centerX, height * 0.775f});
        m_subFpsInput->setString(std::to_string(subbot::state().requestedSubFps));
        m_subFpsInput->setCommonFilter(geode::CommonFilter::Uint);
        m_subFpsInput->setNumericMode(true);
        m_subFpsInput->setMaxCharCount(20);
        m_subFpsInput->setFontScale(std::clamp(m_fontScale * 1.15f, 0.30f, 0.58f));
        // Android keyboards do not always send Enter. Save while typing and
        // again when the field loses focus.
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
        m_mainLayer->addChild(m_subFpsInput, 15);
    }

    m_statusLabel = CCLabelBMFont::create("", "chatFont.fnt");
    if (!m_statusLabel) return false;
    m_statusLabel->setScale(std::clamp(m_fontScale * 0.65f, 0.18f, 0.34f));
    m_statusLabel->setColor(ccc3(190, 215, 238));
    m_statusLabel->setPosition({centerX, height * 0.675f});
    m_statusLabel->setWidth(width * 0.90f);
    m_statusLabel->setAlignment(kCCTextAlignmentCenter);
    m_mainLayer->addChild(m_statusLabel, 10);

    auto* menu = CCMenu::create();
    if (!menu) return false;
    menu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(menu, 30);

    const float buttonHeight = std::clamp(height * (compact ? 0.060f : 0.078f), 22.f, 40.f);
    if (compact) {
        const float leftX = width * 0.275f;
        const float rightX = width * 0.725f;
        const float buttonWidth = width * 0.435f;
        const std::array<float, 6> rows = {
            height * 0.565f, height * 0.475f, height * 0.385f,
            height * 0.295f, height * 0.205f, height * 0.115f
        };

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
        const float leftX = width * 0.185f;
        const float middleX = width * 0.50f;
        const float rightX = width * 0.815f;
        const float buttonWidth = width * 0.285f;
        const std::array<float, 4> rows = {
            height * 0.535f, height * 0.395f,
            height * 0.255f, height * 0.115f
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
    // Never force a minimum larger than the actual logical display: that was
    // the cause of the old cropped/stretched popup on shorter Android screens.
    const float width = std::min(win.width * 0.94f, 660.f);
    const float height = std::min(win.height * 0.90f, 600.f);
    if (width < 210.f || height < 230.f) return nullptr;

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
    auto* background = makeGlassPanel(
        {buttonWidth, buttonHeight},
        ccc3(41, 65, 88),
        225,
        8.f
    );
    if (!background) return nullptr;
    addGloss(background, buttonWidth, buttonHeight, 26.f);

    auto* label = CCLabelBMFont::create(text, "bigFont.fnt");
    if (!label) return nullptr;
    label->setColor(ccc3(228, 241, 253));
    const float fit = (buttonWidth * 0.86f) /
        std::max(1.f, label->getContentSize().width);
    label->setScale(std::clamp(std::min(m_fontScale * 0.95f, fit), 0.16f, 0.46f));
    label->setPosition({buttonWidth * 0.5f, buttonHeight * 0.5f});
    background->addChild(label, 5);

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
        "{}  |  CBF {}  |  TRAJ {}  |  STEP {}\n"
        "EVENTS {}  |  TICK {}  |  SUB {} / {}\n"
        "REQUEST {}  |  EXEC {}  |  {}",
        mode, s.cbfEnabled ? "ON" : "OFF",
        s.trajectoryEnabled ? "ON" : "OFF", stepper,
        s.macro.size(), s.displayedCursor.frame, s.displayedCursor.substep,
        subdivisions, s.requestedSubFps, actualRate,
        s.rateCapped ? "CAPPED FOR MOBILE" : "SLC V3"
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
            log::info("Saved Subbot1.slc to {}", path);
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
    if (!s.trajectoryEnabled) {
        s.trail.clear();
        s.prediction.clear();
        s.hasPreviousTrajectorySample = false;
    }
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
        fmt::format("Saved compatible SLC3 replay to:\n{}", path).c_str(),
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
