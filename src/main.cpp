#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include "Runtime.hpp"
#include "SubbotPanel.hpp"

using namespace geode::prelude;

class $modify(SubbotMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto* menu = this->getChildByID("bottom-menu");
        if (!menu) {
            log::warn("Subbot1: bottom-menu not found");
            return true;
        }

        auto* label = CCLabelBMFont::create("SUBBOT", "bigFont.fnt");
        if (!label) return true;
        label->setScale(0.45f);

        auto* button = CCMenuItemSpriteExtra::create(
            label, this, menu_selector(SubbotMenuLayer::onSubbotButton)
        );
        if (!button) return true;
        button->setID("open-panel"_spr);
        menu->addChild(button);
        menu->updateLayout();
        return true;
    }

    void onSubbotButton(CCObject*) {
        SubbotPanel::create()->show();
    }
};

class $modify(SubbotGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        auto& s = subbot::state();
        if (s.recording && !s.injecting && m_currentStep >= 0 && s.macro.size() < 500000) {
            const auto step = static_cast<std::uint64_t>(m_currentStep);
            if (step >= s.recordStartStep) {
                s.macro.push_back({
                    step - s.recordStartStep,
                    button,
                    !isPlayer1,
                    down
                });
            }
        }
    }

    void update(float dt) {
        auto& s = subbot::state();

        if (s.playing && !s.injecting && m_currentStep >= 0) {
            const auto step = static_cast<std::uint64_t>(m_currentStep);
            if (step >= s.playbackStartStep) {
                const auto relative = step - s.playbackStartStep;
                while (s.playbackIndex < s.macro.size() &&
                       s.macro[s.playbackIndex].tick <= relative) {
                    const auto event = s.macro[s.playbackIndex++];
                    s.injecting = true;
                    this->handleButton(event.down, event.button, !event.player2);
                    s.injecting = false;
                }
                if (s.playbackIndex >= s.macro.size() || relative >= s.playbackStopStep) {
                    s.playing = false;
                }
            }
        }

        GJBaseGameLayer::update(dt);
    }
};

$on_mod(Loaded) {
    subbot::loadSettings();
    log::info("Subbot1 Android runtime loaded.");
}
