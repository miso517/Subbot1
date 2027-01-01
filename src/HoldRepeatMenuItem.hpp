#pragma once

#include <Geode/Geode.hpp>

// A menu item that dispatches once as soon as the finger goes down, then
// repeats until the pointer is released or dragged away. The normal CCMenu
// release activation is suppressed so it cannot add an extra unwanted step.
class HoldRepeatMenuItem final : public CCMenuItemSpriteExtra {
public:
    static HoldRepeatMenuItem* create(
        cocos2d::CCNode* sprite,
        cocos2d::CCObject* target,
        cocos2d::SEL_MenuHandler callback,
        float repeatInterval = 0.02f,
        float initialDelay = 0.18f
    ) {
        auto* item = new HoldRepeatMenuItem();
        if (item && item->init(sprite, nullptr, target, callback)) {
            item->m_repeatInterval = std::max(0.01f, repeatInterval);
            item->m_initialDelay = std::max(0.0f, initialDelay);
            item->autorelease();
            return item;
        }
        CC_SAFE_DELETE(item);
        return nullptr;
    }

    void selected() override {
        CCMenuItemSpriteExtra::selected();
        if (m_held) return;
        m_held = true;
        dispatchStep();
        this->schedule(
            schedule_selector(HoldRepeatMenuItem::repeatStep),
            m_repeatInterval,
            kCCRepeatForever,
            m_initialDelay
        );
    }

    void unselected() override {
        if (m_held) {
            m_held = false;
            this->unschedule(schedule_selector(HoldRepeatMenuItem::repeatStep));
        }
        CCMenuItemSpriteExtra::unselected();
    }

    void activate() override {
        // The selected() callback and timer already dispatched the action.
        // CCMenu calls activate() again on finger-up; ignore that duplicate.
        if (m_held || m_suppressReleaseActivation) {
            m_suppressReleaseActivation = false;
            return;
        }
        CCMenuItemSpriteExtra::activate();
    }

private:
    HoldRepeatMenuItem() = default;

    void dispatchStep() {
        if (!m_held || !isEnabled()) return;
        m_suppressReleaseActivation = true;
        CCMenuItemSpriteExtra::activate();
    }

    void repeatStep(float) {
        dispatchStep();
    }

    bool m_held = false;
    bool m_suppressReleaseActivation = false;
    float m_repeatInterval = 0.02f;
    float m_initialDelay = 0.18f;
};
