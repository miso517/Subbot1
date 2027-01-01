#pragma once

#include <Geode/Geode.hpp>
#include <optional>
#include <vector>

namespace subbot::trajectory {

struct DeathBox {
    cocos2d::CCRect rect;
    cocos2d::CCRect inner;
    float rotation = 0.f;
    float width = 0.f;
    cocos2d::ccColor4F rotatedColor{}, color{}, innerColor{};
};

struct Path {
    int mode = 0;
    bool player2 = false;
    cocos2d::ccColor4F color{};
    float width = 0.f;
    std::vector<cocos2d::CCPoint> points;
    std::optional<DeathBox> death;
};

struct Snapshot {
    double tps = 240.0;
    std::uint32_t frame = 0;
    std::vector<Path> paths;
    bool empty() const { return paths.empty(); }
};

std::vector<cocos2d::CCPoint> thinPoints(
    std::vector<cocos2d::CCPoint> const& points, double tps);
Snapshot thinSnapshot(std::vector<Path> const& paths, double tps, std::uint32_t frame);
void mergeClosePoints(
    std::vector<cocos2d::CCPoint> const& in,
    float minDist,
    std::vector<cocos2d::CCPoint>& out
);
float mergeDistance(float cameraZoom);

} // namespace subbot::trajectory
