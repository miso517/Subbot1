#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>

#include <array>
#include <deque>

namespace subbot::trajectory {

// Silicate-inspired hitbox overlay. Geometry is collected in object-layer
// coordinates and rendered over the level without changing game objects.
class HitboxRenderer final {
public:
    static HitboxRenderer* create(PlayLayer* layer);
    ~HitboxRenderer();

    HitboxRenderer(HitboxRenderer const&) = delete;
    HitboxRenderer& operator=(HitboxRenderer const&) = delete;

    void update(PlayLayer* layer, float dt);
    void clearTrail();

private:
    struct TrailUnit {
        cocos2d::CCRect rect{};
        cocos2d::CCRect inner{};
        std::array<cocos2d::CCPoint, 4> rotated{};
    };

    HitboxRenderer() = default;
    void drawPlayer(PlayerObject* player, cocos2d::ccColor4F color);
    void drawObjects(PlayLayer* layer);
    void drawTrail();

    cocos2d::CCNode* m_parent = nullptr;
    cocos2d::CCDrawNode* m_node = nullptr;
    std::array<std::deque<TrailUnit>, 2> m_trails;
};

} // namespace subbot::trajectory
