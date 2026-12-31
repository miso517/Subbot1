#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include <subbot/core/Substep.hpp>

#include <cstdint>
#include <limits>

using namespace geode::prelude;

class $modify(SubbotMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        auto* menu = this->getChildByID("bottom-menu");
        if (!menu) {
            log::warn("Subbot1: bottom-menu node was not found; skipping menu button.");
            return true;
        }

        auto* label = CCLabelBMFont::create("SUBBOT", "bigFont.fnt");
        if (!label) {
            log::warn("Subbot1: could not create the menu label.");
            return true;
        }

        label->setScale(0.45f);

        auto* button = CCMenuItemSpriteExtra::create(
            label,
            this,
            menu_selector(SubbotMenuLayer::onSubbotButton)
        );
        if (!button) {
            log::warn("Subbot1: could not create the menu button.");
            return true;
        }

        button->setID("open-panel"_spr);
        menu->addChild(button);
        menu->updateLayout();

        return true;
    }

    void onSubbotButton(CCObject*) {
        FLAlertLayer::create(
            "Subbot1",
            "Development build v0.1.0\n\n"
            "The project foundation is installed. The next stages are the "
            "single-owner CBF/physics pipeline, macro recording and playback, "
            "the frame/substep controls, and collision-aware trajectory rendering.\n\n"
            "The uint64 sub-FPS value is a configuration range, not a promise "
            "to execute an unlimited number of physics steps in one rendered frame.",
            "OK"
        )->show();
    }
};

$on_mod(Loaded) {
    log::info(
        "Subbot1 loaded. Maximum representable sub-FPS: {}",
        subbot::core::kMaxSubFps
    );
}
