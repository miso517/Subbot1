#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>

#include <array>
#include <deque>

namespace subbot::trajectory {

class HitboxRenderer final {
public:
    HitboxRenderer() = default;
    ~HitboxRenderer();

    HitboxRenderer(HitboxRenderer const&) = delete;
    HitboxRenderer& operator=(HitboxRenderer const&) = delete;

    bool init(PlayLayer* layer);
    void update(PlayLayer* layer, float dt);
    void clearTrail();
    void shutdown();

private:
    struct TrailUnit {
        cocos2d::CCRect outer;
        cocos2d::CCRect inner;
        std::array<cocos2d::CCPoint, 4> rotated{};
        bool hasRotated = false;
    };

    void syncTransform();
    void drawPlayer(PlayerObject* player);
    void drawObjects();

    PlayLayer* m_layer = nullptr;
    cocos2d::CCNode* m_container = nullptr;
    cocos2d::CCDrawNode* m_drawNode = nullptr;
    std::deque<TrailUnit> m_player1Trail;
    std::deque<TrailUnit> m_player2Trail;
    bool m_initialized = false;
};

HitboxRenderer& hitboxes();

} // namespace subbot::trajectory
