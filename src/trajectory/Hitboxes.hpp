#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/GJBaseGameLayer.hpp>

#include <array>
#include <deque>

namespace subbot::trajectory {

// Silicate-inspired hitbox overlay. It is independent of trajectory
// prediction and uses persistent DrawNodes attached to m_objectLayer.
// PlayLayer::update explicitly rebuilds it every frame, even when prediction
// is disabled.
class Hitboxes final {
public:
    Hitboxes() = default;
    ~Hitboxes();

    Hitboxes(Hitboxes const&) = delete;
    Hitboxes& operator=(Hitboxes const&) = delete;

    void init(GJBaseGameLayer* layer);
    // Reattaches the persistent draw nodes if Geometry Dash reparents them.
    void attach(GJBaseGameLayer* layer);
    void saveToTrail(GJBaseGameLayer* layer, float dt);
    void clearTrail();
    void draw(GJBaseGameLayer* layer);
    void destroy();

    bool initialized() const { return m_initialized; }

private:
    struct TrailUnit {
        cocos2d::CCRect rect{};
        cocos2d::CCRect inner{};
        std::array<cocos2d::CCPoint, 4> rotated{};
        bool hasRotated = false;
    };

    class DrawNode;

    static constexpr std::size_t kTrailLimit = 360;

    void drawPlayer(PlayerObject* player, bool player2);
    void drawObjects(GJBaseGameLayer* layer);
    void drawTrail(GJBaseGameLayer* layer);

    DrawNode* m_drawNode = nullptr;
    DrawNode* m_trailNode = nullptr;
    GJBaseGameLayer* m_gameLayer = nullptr;
    std::array<std::deque<TrailUnit>, 2> m_trails;
    bool m_initialized = false;
};

} // namespace subbot::trajectory
