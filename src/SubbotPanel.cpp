#include "SubbotPanel.hpp"
#include "Runtime.hpp"
#include "SlcReplay.hpp"
#include "HoldRepeatMenuItem.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <string>

using namespace geode::prelude;

namespace subbot::physics {
void reset();
void beginBackstepHistory(PlayLayer*);
void clearBackstepHistory();
bool stepBackward(PlayLayer*);
}

namespace {
void drawRoundedRect(
    cocos2d::CCDrawNode* node,
    float width,
    float height,
    float radius,
    cocos2d::ccColor4F fill,
    float borderWidth = 0.f,
    cocos2d::ccColor4F border = ccc4f(0.f, 0.f, 0.f, 0.f)
) {
    if (!node || width <= 0.f || height <= 0.f) return;
    radius = std::clamp(radius, 0.f, std::min(width, height) * 0.5f);

    constexpr int kSegmentsPerCorner = 7;
    std::array<cocos2d::CCPoint, kSegmentsPerCorner * 4> vertices{};
    const cocos2d::CCPoint centers[4] = {
        {radius, radius},
        {width - radius, radius},
        {width - radius, height - radius},
        {radius, height - radius}
    };
    const float startAngles[4] = {180.f, 270.f, 0.f, 90.f};
    std::size_t index = 0;
    for (int corner = 0; corner < 4; ++corner) {
        for (int segment = 0; segment < kSegmentsPerCorner; ++segment) {
            const float angle = CC_DEGREES_TO_RADIANS(
                startAngles[corner] + 90.f * segment /
                    static_cast<float>(kSegmentsPerCorner - 1)
            );
            vertices[index++] = cocos2d::CCPoint(
                centers[corner].x + static_cast<float>(std::cos(angle)) * radius,
                centers[corner].y + static_cast<float>(std::sin(angle)) * radius
            );
        }
    }
    node->drawPolygon(
        vertices.data(),
        static_cast<unsigned int>(vertices.size()),
        fill,
        borderWidth,
        border
    );
}

cocos2d::CCDrawNode* makeGlassPanel(
    cocos2d::CCSize size,
    cocos2d::ccColor3B tint,
    GLubyte opacity,
    float inset = 10.f
) {
    auto* panel = cocos2d::CCDrawNode::create();
    if (!panel) return nullptr;
    panel->setContentSize(size);
    panel->setAnchorPoint({0.5f, 0.5f});
    panel->disableDrawArea();

    const auto fill = ccc4f(
        tint.r / 255.f,
        tint.g / 255.f,
        tint.b / 255.f,
        opacity / 255.f
    );
    const auto edge = ccc4f(0.82f, 0.91f, 1.0f, 0.28f);
    drawRoundedRect(panel, size.width, size.height, inset, fill, 0.8f, edge);
    return panel;
}

void addGloss(cocos2d::CCNode* parent, float width, float height, float alpha = 24.f) {
    if (!parent) return;
    auto* shine = cocos2d::CCDrawNode::create();
    if (!shine) return;
    const float shineWidth = std::max(1.f, width - 14.f);
    const float shineHeight = std::max(2.f, height * 0.22f);
    shine->setContentSize({shineWidth, shineHeight});
    shine->setAnchorPoint({0.5f, 0.5f});
    shine->disableDrawArea();
    drawRoundedRect(
        shine,
        shineWidth,
        shineHeight,
        std::min(8.f, shineHeight * 0.5f),
        ccc4f(0.82f, 0.92f, 1.0f, alpha / 255.f)
    );
    shine->setPosition({width * 0.5f, height * 0.80f});
    parent->addChild(shine, 3);
}
} // namespace

bool SubbotPanel::init(float width, float height) {
    if (!Popup::init(width, height, "GJ_square01.png")) return false;

    // Keep Popup's frame but remove the orange/brown tint from GD's default
    // artwork. Tinting the actual NineSlice prevents orange from bleeding
    // through the translucent glass surfaces.
    if (m_bgSprite) m_bgSprite->setVisible(false);
    setTitle("SUBBOT", "bigFont.fnt", 0.58f);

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
        ccc3(10, 18, 31),
        252,
        16.f
    );
    if (!surface) return false;
    surface->setPosition({width * 0.5f, height * 0.5f});
    m_mainLayer->addChild(surface, -5);
    addGloss(surface, width - 10.f, height - 10.f, 16.f);

    // The rounded glass surface is the frame; avoid an extra rectangular outline.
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
    m_statusLabel->setScale(std::clamp(m_fontScale * 1.35f, 0.42f, 0.58f));
    m_statusLabel->setColor(ccc3(190, 215, 238));
    m_statusLabel->setPosition({centerX, height * 0.675f});
    m_statusLabel->setWidth(width * 0.90f);
    m_statusLabel->setAlignment(kCCTextAlignmentCenter);
    m_mainLayer->addChild(m_statusLabel, 10);

    // Silicate-style navigation + a translucent rounded settings card.
    // This is a native Cocos/Geode mobile port of the source layout: the
    // original Tabby/ImGui Win32 renderer cannot run on Android unchanged.
    auto* navigationTitle = CCLabelBMFont::create("NAVIGATION", "chatFont.fnt");
    if (navigationTitle) {
        navigationTitle->setScale(std::clamp(m_fontScale * 0.82f, 0.27f, 0.40f));
        navigationTitle->setColor(ccc3(150, 178, 205));
        navigationTitle->setPosition({centerX, height * 0.595f});
        m_mainLayer->addChild(navigationTitle, 10);
    }

    const float buttonHeight = std::clamp(height * (compact ? 0.060f : 0.074f), 22.f, 40.f);
    const float tabY = height * 0.545f;
    const float tabW = width * 0.182f;
    const float tabXs[5] = {
        width * 0.105f, width * 0.3025f, width * 0.5f,
        width * 0.6975f, width * 0.895f
    };
    for (int i = 0; i < 5; ++i) m_tabCenters[i] = tabXs[i];
    m_tabUnderlineY = tabY - buttonHeight * 0.72f;

    auto* tabMenu = CCMenu::create();
    if (!tabMenu) return false;
    tabMenu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(tabMenu, 30);
    addTextButton(tabMenu, "RECORD", tabXs[0], tabY, tabW, buttonHeight,
        menu_selector(SubbotPanel::onTabBot));
    addTextButton(tabMenu, "ASSIST", tabXs[1], tabY, tabW, buttonHeight,
        menu_selector(SubbotPanel::onTabAssist));
    addTextButton(tabMenu, "PREDICT", tabXs[2], tabY, tabW, buttonHeight,
        menu_selector(SubbotPanel::onTabPrediction));
    addTextButton(tabMenu, "STEP", tabXs[3], tabY, tabW, buttonHeight,
        menu_selector(SubbotPanel::onTabStep));
    addTextButton(tabMenu, "TOOLS", tabXs[4], tabY, tabW, buttonHeight,
        menu_selector(SubbotPanel::onTabTools));

    m_activeTabUnderline = CCLayerColor::create(
        ccc4(166, 207, 255, 190),
        tabW * 0.46f,
        std::max(1.5f, 2.0f * m_fontScale)
    );
    if (m_activeTabUnderline) {
        m_activeTabUnderline->setAnchorPoint({0.5f, 0.5f});
        m_activeTabUnderline->setPosition({tabXs[0], m_tabUnderlineY});
        m_mainLayer->addChild(m_activeTabUnderline, 35);
    }

    for (auto& page : m_pages) {
        page = CCMenu::create();
        if (!page) return false;
        page->setPosition({0.f, 0.f});
        m_mainLayer->addChild(page, 25);
    }

    // Silicate's settingsCard treatment: very low-opacity cool fill,
    // rounded corners and a fine pale border. Keep the card fixed to the
    // content area so it never stretches labels or controls.
    const float cardWidth = width * 0.92f;
    const float cardHeight = height * 0.465f;
    auto* card = makeGlassPanel(
        {cardWidth, cardHeight},
        ccc3(34, 53, 76),
        164,
        15.f
    );
    if (card) {
        card->setPosition({centerX, height * 0.275f});
        m_mainLayer->addChild(card, 6);
        auto* cardGloss = CCLayerColor::create(
            ccc4(240, 247, 255, 9),
            cardWidth - 16.f,
            cardHeight * 0.22f
        );
        if (cardGloss) {
            cardGloss->setPosition({8.f, cardHeight * 0.74f});
            card->addChild(cardGloss, 2);
        }
    }

    auto* mainTitle = CCLabelBMFont::create("MAIN", "chatFont.fnt");
    if (mainTitle) {
        mainTitle->setScale(std::clamp(m_fontScale * 0.82f, 0.27f, 0.40f));
        mainTitle->setColor(ccc3(150, 178, 205));
        mainTitle->setPosition({centerX, height * 0.475f});
        m_mainLayer->addChild(mainTitle, 10);
    }

    const float buttonY1 = height * 0.385f;
    const float buttonY2 = height * 0.265f;
    const float buttonY3 = height * 0.145f;
    const float leftX = width * 0.27f;
    const float rightX = width * 0.73f;
    const float buttonWidth = width * 0.43f;

    // RECORD tab.
    addTextButton(m_pages[0], "RECORD", leftX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onRecord));
    addTextButton(m_pages[0], "STOP", rightX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onStop));
    addTextButton(m_pages[0], "PLAY", leftX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onPlay));
    addTextButton(m_pages[0], "SAVE .SLC", rightX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onExportSlc));

    // ASSIST tab: core toggles plus the Silicate-style hitbox overlay.
    addTextButton(m_pages[1], "CBF", leftX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleCBF));
    addTextButton(m_pages[1], "TRAJECTORY", rightX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleTrajectory));
    addTextButton(m_pages[1], "STEPPER", leftX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleStepper));
    addTextButton(m_pages[1], "PAUSE / RUN", rightX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onTogglePause));
    addTextButton(m_pages[1], "HITBOXES", leftX, buttonY3, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleHitboxes));
    addTextButton(m_pages[1], "HB TRAIL", rightX, buttonY3, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleHitboxTrail));

    // PREDICTION tab mirrors Silicate's trajectory settings card.
    addTextButton(m_pages[2], "X TRAIL", leftX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleTrail));
    addTextButton(m_pages[2], "LENGTH -", rightX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onTrajectoryLengthDown));
    addTextButton(m_pages[2], "LENGTH +", leftX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onTrajectoryLengthUp));
    addTextButton(m_pages[2], "WIDTH -", rightX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onTrajectoryWidthDown));
    addTextButton(m_pages[2], "WIDTH +", leftX, buttonY3, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onTrajectoryWidthUp));
    addTextButton(m_pages[2], "OBJECT HITBOXES", rightX, buttonY3, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onToggleObjectHitboxes));

    // STEP tab.
    addTextButton(m_pages[3], "> SUBSTEP", leftX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onStepSubstep), true);
    addTextButton(m_pages[3], "> FRAME", rightX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onStepFrame), true);
    addTextButton(m_pages[3], "> PHYSICS TICK", leftX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onStepTick), true);
    addTextButton(m_pages[3], "BACK", rightX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onBackstep), true);
    // Silicate-style repeat speed multipliers. Each option is a direct
    // choice so users can switch to 1x, 2x, 4x, 8x or 12x without cycling.
    constexpr std::array<std::uint32_t, 5> holdMultipliers = {1, 2, 4, 8, 12};
    const float multiplierWidth = width * 0.17f;
    const float multiplierCenters[] = {
        width * 0.10f, width * 0.30f, width * 0.50f,
        width * 0.70f, width * 0.90f
    };
    for (std::size_t i = 0; i < holdMultipliers.size(); ++i) {
        const auto label = fmt::format("{}X", holdMultipliers[i]);
        auto* item = addTextButton(
            m_pages[3], label.c_str(), multiplierCenters[i], buttonY3,
            multiplierWidth, buttonHeight,
            menu_selector(SubbotPanel::onHoldMultiplier)
        );
        if (item) item->setTag(static_cast<int>(holdMultipliers[i]));
    }

    // TOOLS tab.
    addTextButton(m_pages[4], "CURSOR -", leftX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onCursorBack));
    addTextButton(m_pages[4], "CURSOR +", rightX, buttonY1, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onCursorForward));
    addTextButton(m_pages[4], "SUBSTEP -", leftX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onCursorSubBack));
    addTextButton(m_pages[4], "SUBSTEP +", rightX, buttonY2, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onCursorSubForward));
    addTextButton(m_pages[4], "HOLD DELAY -", leftX, buttonY3, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onHoldDelayDown));
    addTextButton(m_pages[4], "HOLD DELAY +", rightX, buttonY3, buttonWidth, buttonHeight,
        menu_selector(SubbotPanel::onHoldDelayUp));
    setPage(0);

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
    SEL_MenuHandler callback,
    bool repeatOnHold
) {
    // True blue-gray glass, independent of GD's orange GJ_square01 art.
    auto* background = makeGlassPanel(
        {buttonWidth, buttonHeight},
        ccc3(42, 74, 108),
        218,
        8.f
    );
    if (!background) return nullptr;
    addGloss(background, buttonWidth, buttonHeight, 24.f);

    auto* label = CCLabelBMFont::create(text, "bigFont.fnt");
    if (!label) return nullptr;
    const std::string buttonText(text);
    if (buttonText == "STEPPER") m_stepperToggleLabel = label;
    else if (buttonText == "TRAJECTORY") m_trajectoryToggleLabel = label;
    else if (buttonText == "CBF") m_cbfToggleLabel = label;
    else if (buttonText == "1X") m_holdMultiplierLabels[0] = label;
    else if (buttonText == "2X") m_holdMultiplierLabels[1] = label;
    else if (buttonText == "4X") m_holdMultiplierLabels[2] = label;
    else if (buttonText == "8X") m_holdMultiplierLabels[3] = label;
    else if (buttonText == "12X") m_holdMultiplierLabels[4] = label;
    label->setColor(ccc3(228, 241, 253));
    const float fit = (buttonWidth * 0.86f) /
        std::max(1.f, label->getContentSize().width);
    label->setScale(std::clamp(std::min(m_fontScale * 0.95f, fit), 0.16f, 0.46f));
    label->setPosition({buttonWidth * 0.5f, buttonHeight * 0.5f});
    background->addChild(label, 5);

    CCMenuItemSpriteExtra* item = repeatOnHold
        ? static_cast<CCMenuItemSpriteExtra*>(
            HoldRepeatMenuItem::create(background, this, callback)
        )
        : CCMenuItemSpriteExtra::create(background, this, callback);
    if (!item) return nullptr;
    item->setPosition({x, y});
    menu->addChild(item);
    return item;
}

void SubbotPanel::setPage(int page) {
    page = std::clamp(page, 0, 4);
    for (int i = 0; i < 5; ++i)
        if (m_pages[i]) m_pages[i]->setVisible(i == page);
    if (m_activeTabUnderline) {
        m_activeTabUnderline->setPosition({
            m_tabCenters[page], m_tabUnderlineY
        });
    }
}

void SubbotPanel::onTabBot(CCObject*) { setPage(0); }
void SubbotPanel::onTabAssist(CCObject*) { setPage(1); }
void SubbotPanel::onTabPrediction(CCObject*) { setPage(2); }
void SubbotPanel::onTabStep(CCObject*) { setPage(3); }
void SubbotPanel::onTabTools(CCObject*) { setPage(4); }

void SubbotPanel::refreshStatus() {
    if (!m_statusLabel) return;
    const auto& s = subbot::state();
    const std::string mode = s.recording ? "REC" : (s.playing ? "PLAY" : "IDLE");
    const std::string stepper = !s.stepperEnabled ? "OFF" :
        (s.stepperPaused ? "PAUSED" : "RUNNING");
    const auto subdivisions = subbot::substepsPerPhysicsTick();
    const auto status = fmt::format(
        "{}  |  CBF {}  |  TRAJ {}  |  STEP {}\n"
        "EVENTS {}  |  TICK {}  |  SUB {} / {}\n"
        "SUB-FPS {}  |  PRED {:.2f}s / {:.2f}px\n"
        "HOLD {}X  ({} RPS) / {}ms  |  PLAYER HB {} / OBJECT HB {} / TRAIL {}",
        mode, s.cbfEnabled ? "ON" : "OFF",
        s.trajectoryEnabled ? "ON" : "OFF", stepper,
        s.macro.size(), s.displayedCursor.frame, s.displayedCursor.substep,
        subdivisions, s.requestedSubFps,
        s.trajectoryLength, s.trajectoryWidth,
        s.holdRepeatMultiplier,
        s.holdRepeatRate * s.holdRepeatMultiplier,
        s.holdRepeatDelayMs,
        s.hitboxesEnabled ? "ON" : "OFF",
        s.objectHitboxesEnabled ? "ON" : "OFF",
        s.hitboxTrailEnabled ? "ON" : "OFF"
    );
    m_statusLabel->setString(status.c_str());

    // Make the toggles explicit. The old "X STEP" wording was easy to
    // mistake for a button icon and the recording shows the stepper stayed OFF.
    if (m_stepperToggleLabel) {
        m_stepperToggleLabel->setString(s.stepperEnabled ? "STEPPER ON" : "STEPPER OFF");
        m_stepperToggleLabel->setColor(s.stepperEnabled
            ? ccc3(150, 255, 205) : ccc3(228, 241, 253));
    }
    if (m_trajectoryToggleLabel) {
        m_trajectoryToggleLabel->setString(s.trajectoryEnabled ? "TRAJECTORY ON" : "TRAJECTORY OFF");
        m_trajectoryToggleLabel->setColor(s.trajectoryEnabled
            ? ccc3(150, 225, 255) : ccc3(228, 241, 253));
    }
    if (m_cbfToggleLabel) {
        m_cbfToggleLabel->setString(s.cbfEnabled ? "CBF ON" : "CBF OFF");
        m_cbfToggleLabel->setColor(s.cbfEnabled
            ? ccc3(150, 255, 205) : ccc3(228, 241, 253));
    }

    constexpr std::uint32_t multiplierValues[] = {1, 2, 4, 8, 12};
    for (std::size_t i = 0; i < std::size(multiplierValues); ++i) {
        if (m_holdMultiplierLabels[i]) {
            const bool active = s.holdRepeatMultiplier == multiplierValues[i];
            m_holdMultiplierLabels[i]->setColor(active
                ? ccc3(116, 255, 211) : ccc3(228, 241, 253));
        }
    }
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
        subbot::clearAdvanceQueue();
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

void SubbotPanel::onToggleTrail(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryTrailEnabled = !s.trajectoryTrailEnabled;
    if (!s.trajectoryTrailEnabled) s.trail.clear();
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onTrajectoryLengthDown(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryLength = std::max(0.05, s.trajectoryLength - 0.05);
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onTrajectoryLengthUp(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryLength = std::min(5.0, s.trajectoryLength + 0.05);
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onTrajectoryWidthDown(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryWidth = std::max(0.5, s.trajectoryWidth - 0.25);
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onTrajectoryWidthUp(CCObject*) {
    auto& s = subbot::state();
    s.trajectoryWidth = std::min(8.0, s.trajectoryWidth + 0.25);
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
    subbot::clearAdvanceQueue();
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

    subbot::clearAdvanceQueue();
    s.stepperPaused = !s.stepperPaused;
    refreshStatus();
}

void SubbotPanel::onToggleHitboxes(CCObject*) {
    auto& s = subbot::state();
    s.hitboxesEnabled = !s.hitboxesEnabled;
    if (!s.hitboxesEnabled) s.hitboxTrailEnabled = false;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onToggleHitboxTrail(CCObject*) {
    auto& s = subbot::state();
    s.hitboxTrailEnabled = !s.hitboxTrailEnabled;
    if (s.hitboxTrailEnabled) s.hitboxesEnabled = true;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onToggleObjectHitboxes(CCObject*) {
    auto& s = subbot::state();
    s.objectHitboxesEnabled = !s.objectHitboxesEnabled;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onHoldMultiplier(CCObject* sender) {
    auto* item = static_cast<CCMenuItem*>(sender);
    if (!item) return;

    const auto value = static_cast<std::uint32_t>(item->getTag());
    switch (value) {
        case 1: case 2: case 4: case 8: case 12:
            subbot::state().holdRepeatMultiplier = value;
            subbot::saveSettings();
            refreshStatus();
            break;
        default:
            break;
    }
}

void SubbotPanel::onHoldDelayDown(CCObject*) {
    auto& s = subbot::state();
    s.holdRepeatDelayMs = s.holdRepeatDelayMs <= 25 ? 0 : s.holdRepeatDelayMs - 25;
    subbot::saveSettings();
    refreshStatus();
}

void SubbotPanel::onHoldDelayUp(CCObject*) {
    auto& s = subbot::state();
    s.holdRepeatDelayMs = std::min<std::uint32_t>(2000, s.holdRepeatDelayMs + 25);
    subbot::saveSettings();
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
    subbot::queueAdvance(subbot::StepAdvance::Substep);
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
    subbot::queueAdvance(subbot::StepAdvance::Frame);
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
    subbot::queueAdvance(subbot::StepAdvance::PhysicsTick);
    refreshStatus();
}

void SubbotPanel::onBackstep(CCObject*) {
    auto* layer = PlayLayer::get();
    // This control repeats while held, so avoid opening an alert on every
    // timer tick when the history has reached its oldest snapshot.
    (void)subbot::physics::stepBackward(layer);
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
