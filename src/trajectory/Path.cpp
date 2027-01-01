#include "Path.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace subbot::trajectory {

constexpr double BASE_TPS = 240.0;
constexpr float MERGE_SCREEN_PX = 2.f;

std::vector<CCPoint> thinPoints(std::vector<CCPoint> const& points, double tps) {
    if (tps <= BASE_TPS || points.size() <= 2) return points;

    std::vector<CCPoint> out;
    out.reserve(points.size());
    out.push_back(points.front());
    double last = 0.0;

    for (size_t i = 1; i + 1 < points.size(); i++) {
        const double slot = std::floor(static_cast<double>(i) * BASE_TPS / tps);
        if (slot != last) {
            out.push_back(points[i]);
            last = slot;
        }
    }

    out.push_back(points.back());
    return out;
}

Snapshot thinSnapshot(std::vector<Path> const& paths, double tps, std::uint32_t frame) {
    Snapshot snap;
    snap.tps = tps;
    snap.frame = frame;
    snap.paths.reserve(paths.size());

    for (auto const& path : paths) {
        Path copy = path;
        copy.points = thinPoints(path.points, tps);
        snap.paths.push_back(std::move(copy));
    }

    return snap;
}

void mergeClosePoints(
    std::vector<CCPoint> const& in,
    float minDist,
    std::vector<CCPoint>& out
) {
    out.clear();
    if (in.size() <= 2) {
        out = in;
        return;
    }

    auto distSq = [](CCPoint a, CCPoint b) {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        return dx * dx + dy * dy;
    };

    const float minSq = minDist * minDist;
    out.reserve(in.size());
    out.push_back(in.front());

    for (size_t i = 1; i + 1 < in.size(); i++) {
        if (distSq(in[i], out.back()) >= minSq) out.push_back(in[i]);
    }

    if (out.size() > 1 && distSq(in.back(), out.back()) < minSq) {
        out.back() = in.back();
    } else {
        out.push_back(in.back());
    }
}

float mergeDistance(float cameraZoom) {
    auto* director = CCDirector::sharedDirector();
    auto* view = director ? director->getOpenGLView() : nullptr;
    const float logicalWidth = director ? director->getWinSize().width : 1.f;
    const float frameWidth = view ? view->getFrameSize().width : logicalWidth;
    const float pixelsPerPoint = frameWidth / std::max(1.f, logicalWidth);
    return MERGE_SCREEN_PX /
        std::max(0.0001f, cameraZoom * pixelsPerPoint);
}

} // namespace subbot::trajectory
