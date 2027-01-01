#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

class SubbotPanel final : public geode::Popup {
public:
    static SubbotPanel* create();

private:
    bool init(float width, float height);
    ::CCMenuItemSpriteExtra* addTextButton(
        cocos2d::CCMenu*, const char*, float, float, float, float,
        cocos2d::SEL_MenuHandler,
        bool repeatOnHold = false
    );
    void refreshStatus();
    void setPage(int page);
    void onTabBot(cocos2d::CCObject*);
    void onTabAssist(cocos2d::CCObject*);
    void onTabPrediction(cocos2d::CCObject*);
    void onTabStep(cocos2d::CCObject*);
    void onTabTools(cocos2d::CCObject*);
    void onSubFpsChanged(std::string const&);
    void onRecord(cocos2d::CCObject*);
    void onStop(cocos2d::CCObject*);
    void onPlay(cocos2d::CCObject*);
    void onToggleCBF(cocos2d::CCObject*);
    void onToggleTrajectory(cocos2d::CCObject*);
    void onToggleTrail(cocos2d::CCObject*);
    void onToggleStepper(cocos2d::CCObject*);
    void onTogglePause(cocos2d::CCObject*);
    void onToggleHitboxes(cocos2d::CCObject*);
    void onToggleHitboxTrail(cocos2d::CCObject*);
    void onToggleObjectHitboxes(cocos2d::CCObject*);
    void onHoldMultiplier(cocos2d::CCObject*);
    void onHoldDelayDown(cocos2d::CCObject*);
    void onHoldDelayUp(cocos2d::CCObject*);
    void onStepSubstep(cocos2d::CCObject*);
    void onStepFrame(cocos2d::CCObject*);
    void onStepTick(cocos2d::CCObject*);
    void onBackstep(cocos2d::CCObject*);
    void onExportSlc(cocos2d::CCObject*);
    void onTrajectoryLengthDown(cocos2d::CCObject*);
    void onTrajectoryLengthUp(cocos2d::CCObject*);
    void onTrajectoryWidthDown(cocos2d::CCObject*);
    void onTrajectoryWidthUp(cocos2d::CCObject*);
    void onCursorBack(cocos2d::CCObject*);
    void onCursorForward(cocos2d::CCObject*);
    void onCursorSubBack(cocos2d::CCObject*);
    void onCursorSubForward(cocos2d::CCObject*);

    geode::TextInput* m_subFpsInput = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    cocos2d::CCLabelBMFont* m_stepperToggleLabel = nullptr;
    cocos2d::CCLabelBMFont* m_trajectoryToggleLabel = nullptr;
    cocos2d::CCLabelBMFont* m_cbfToggleLabel = nullptr;
    cocos2d::CCLabelBMFont* m_holdMultiplierLabels[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    cocos2d::CCLayerColor* m_activeTabUnderline = nullptr;
    float m_tabCenters[5] = {};
    float m_tabUnderlineY = 0.f;
    float m_fontScale = 0.5f;
    cocos2d::CCMenu* m_pages[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
};
