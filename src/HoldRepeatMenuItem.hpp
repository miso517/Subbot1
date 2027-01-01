#pragma once

#include <Geode/Geode.hpp>
#include "Runtime.hpp"

#include <algorithm>
#include <cmath>

// Touch equivalent of Silicate's held-key repeat manager.
// Dispatch once on touch-down, wait the configurable hold delay, then catch
// up to the configured repeat frequency using elapsed scheduler time.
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
        m_elapsed = 0.0;
        m_repeatElapsed = 0.0;
        m_repeating = false;
        m_lastFrequency = static_cast<double>(subbot::state().holdRepeatRate);

        dispatchStep();
        // Zero interval means one scheduler callback per rendered frame.
        this->schedule(
            schedule_selector(HoldRepeatMenuItem::repeatStep),
            0.0f,
            kCCRepeatForever,
            0.0f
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
        // selected() and repeatStep() already dispatched the action.
        // Ignore the extra CCMenu activation on finger-up.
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

    void repeatStep(float dt) {
        if (!m_held || !isEnabled() || !std::isfinite(dt) || dt <= 0.0f)
            return;

        const auto& settings = subbot::state();
        const double frequency = std::clamp(
            std::isfinite(settings.holdRepeatRate)
                ? settings.holdRepeatRate : 30.0,
            1.0, 240.0
        );
        const double holdDelay = std::clamp(
            std::isfinite(settings.holdRepeatDelayMs)
                ? settings.holdRepeatDelayMs / 1000.0 : 0.5,
            0.0, 5.0
        );
        const double interval = 1.0 / frequency;

        m_elapsed += static_cast<double>(dt);
        std::uint64_t repeatCount = 0;

        if (!m_repeating) {
            if (m_elapsed < holdDelay) return;
            m_repeating = true;
            m_repeatElapsed = m_elapsed - holdDelay;
            m_lastFrequency = frequency;
            repeatCount = 1;
        } else {
            if (std::abs(m_lastFrequency - frequency) > 1.0e-9) {
                m_repeatElapsed = 0.0;
                m_lastFrequency = frequency;
            }
            m_repeatElapsed += static_cast<double>(dt);
        }

        const auto elapsedRepeats = static_cast<std::uint64_t>(
            m_repeatElapsed / interval
        );
        m_repeatElapsed -= static_cast<double>(elapsedRepeats) * interval;

        // PlayLayer consumes one manual time delta per rendered scheduler
        // cycle. Drop missed cycles above refresh rate instead of queuing a
        // delayed burst that continues after the user releases the button.
        repeatCount = std::min<std::uint64_t>(
            1, repeatCount + static_cast<std::uint64_t>(elapsedRepeats > 0)
        );
        if (repeatCount) dispatchStep();
    }

    bool m_held = false;
    bool m_suppressReleaseActivation = false;
    bool m_repeating = false;
    double m_elapsed = 0.0;
    double m_repeatElapsed = 0.0;
    double m_lastFrequency = 30.0;
};
