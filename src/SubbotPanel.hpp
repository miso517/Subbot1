#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

class SubbotPanel final : public geode::Popup {
public:
    static SubbotPanel* create();

private:
    bool init(float width, float height);
    cocos2d::CCMenuItemSpriteExtra* addTextButton(
        cocos2d::CCMenu* menu, const char* text, float x, float y,
        cocos2d::SEL_MenuHandler callback
    );
    void refreshStatus();
    void onSubFpsChanged(std::string const& value);
    void onRecord(cocos2d::CCObject*);
    void onStop(cocos2d::CCObject*);
    void onPlay(cocos2d::CCObject*);
    void onToggleCBF(cocos2d::CCObject*);
    void onToggleTrajectory(cocos2d::CCObject*);

    geode::TextInput* m_subFpsInput = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    float m_fontScale = 0.5f;
};
