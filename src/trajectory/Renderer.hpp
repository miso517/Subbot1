#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <array>
#include <deque>
#include <vector>

#include "Path.hpp"

namespace subbot::trajectory {

class DrawNode final : public cocos2d::CCDrawNode {
public:
    static DrawNode* create();
};

class Renderer final {
public:
    static Renderer* create(PlayLayer* layer);
    ~Renderer();

    Renderer(Renderer const&) = delete;
    Renderer& operator=(Renderer const&) = delete;

    void clear();
    void setVisible(bool visible);
    void draw(
        std::vector<Path> const& paths,
        float minDist,
        GJBaseGameLayer* gameLayer,
        bool drawHitboxes,
        bool drawHitboxTrail,
        float dt
    );
    cocos2d::CCPoint convertPlayerPoint(
        PlayerObject* player, cocos2d::CCPoint point
    ) const;
    cocos2d::CCRect convertPlayerRect(
        PlayerObject* player, cocos2d::CCRect rect
    ) const;
    bool visible() const;

private:
    Renderer() = default;

    struct HitboxTrailSample {
        cocos2d::CCRect outer{};
        cocos2d::CCRect inner{};
        std::array<cocos2d::CCPoint, 4> oriented{};
        bool hasOriented = false;
    };

    void syncToObjectLayer();
    void captureHitboxTrail(GJBaseGameLayer* gameLayer, float dt);
    void drawHitboxTrail(float zoom);

    DrawNode* m_node = nullptr;
    cocos2d::CCNode* m_parent = nullptr;
    cocos2d::CCNode* m_objectLayer = nullptr;
    std::array<std::deque<HitboxTrailSample>, 2> m_hitboxTrail;
    float m_hitboxTrailAccumulator = 0.f;
    std::vector<cocos2d::CCPoint> m_merged;
};

} // namespace subbot::trajectory
