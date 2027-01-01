#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/GJBaseGameLayer.hpp>

#include <array>
#include <deque>

namespace subbot::trajectory {

// Silicate-style hitbox overlay. It is deliberately independent of the
// trajectory renderer: this container is attached to PlayLayer and redraws
// from visit(), so hitboxes remain visible even when prediction is disabled.
class Hitboxes final {
public:
    Hitboxes() = default;
    ~Hitboxes();

    Hitboxes(Hitboxes const&) = delete;
    Hitboxes& operator=(Hitboxes const&) = delete;

    void init(GJBaseGameLayer* layer);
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

    class Container;
    class DrawNode;

    static constexpr std::size_t kTrailLimit = 360;

    void syncToObjectLayer();
    void drawPlayer(PlayerObject* player, bool player2);
    void drawObjects(GJBaseGameLayer* layer);
    void drawTrail(GJBaseGameLayer* layer);

    Container* m_container = nullptr;
    DrawNode* m_drawNode = nullptr;
    DrawNode* m_trailNode = nullptr;
    GJBaseGameLayer* m_gameLayer = nullptr;
    std::array<std::deque<TrailUnit>, 2> m_trails;
    bool m_initialized = false;
};

} // namespace subbot::trajectory
