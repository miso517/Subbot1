#pragma once

#include <Geode/Geode.hpp>
#include "Runtime.hpp"

#include <algorithm>
#include <cstdint>

// Silicate-style hold repeat, driven by elapsed scheduler time instead of a
// fixed CCNode schedule. One immediate action is sent on touch-down; the
// configured delay and repeat frequency govern subsequent actions.
class HoldRepeatMenuItem final : public CCMenuItemSpriteExtra {
public:
    static HoldRepeatMenuItem* create(
        cocos2d::CCNode* sprite,
        cocos2d::CCObject* target,
        cocos2d::SEL_MenuHandler callback
    ) {
        auto* item = new HoldRepeatMenuItem();
        if (item && item->init(sprite, nullptr, target, callback)) {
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
        m_suppressReleaseActivation = true;
        m_heldSeconds = 0.0;
        m_repeatAccumulator = 0.0;
        m_repeatStarted = false;
        dispatchStep();
        this->scheduleUpdate();
    }

    void unselected() override {
        if (m_held) {
            m_held = false;
            this->unscheduleUpdate();
        }
        CCMenuItemSpriteExtra::unselected();
    }

    void activate() override {
        // CCMenu calls activate again on finger-up. The initial touch-down
        // action and all repeat actions have already been dispatched.
        if (m_suppressReleaseActivation || m_held) {
            m_suppressReleaseActivation = false;
            return;
        }
        CCMenuItemSpriteExtra::activate();
    }

    void update(float dt) override {
        if (!m_held || !isEnabled()) return;

        dt = std::clamp(dt, 0.f, 0.25f);
        m_heldSeconds += static_cast<double>(dt);

        const auto& settings = subbot::state();
        const double delay = static_cast<double>(settings.holdRepeatDelayMs) / 1000.0;
        if (!m_repeatStarted) {
            if (m_heldSeconds < delay) return;
            m_repeatStarted = true;
            m_repeatAccumulator = 0.0;
        }

        const auto rate = std::clamp<std::uint32_t>(
            settings.holdRepeatRate, 1, 240
        );
        const double interval = 1.0 / static_cast<double>(rate);
        m_repeatAccumulator += static_cast<double>(dt);

        // Bound per-frame work while retaining backlog after a long stall.
        // This makes held input deterministic and prevents a giant catch-up
        // burst after Android resumes from the background.
        unsigned dispatched = 0;
        while (m_repeatAccumulator >= interval && dispatched < 16) {
            dispatchStep();
            m_repeatAccumulator -= interval;
            ++dispatched;
        }
    }

private:
    HoldRepeatMenuItem() = default;

    void dispatchStep() {
        if (!m_held || !isEnabled()) return;
        CCMenuItemSpriteExtra::activate();
    }

    bool m_held = false;
    bool m_suppressReleaseActivation = false;
    bool m_repeatStarted = false;
    double m_heldSeconds = 0.0;
    double m_repeatAccumulator = 0.0;
};
