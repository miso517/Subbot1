#include "Renderer.hpp"

#include <array>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace subbot::trajectory {

DrawNode* DrawNode::create() {
    auto* node = new DrawNode();
    if (node && node->init()) {
        node->autorelease();
        // Match Silicate's TrajectoryDrawNode: segments are line outlines,
        // not filled triangles. This is required for thin mobile trajectories.
        node->m_bUseArea = false;
        return node;
    }
    CC_SAFE_DELETE(node);
    return nullptr;
}

Renderer* Renderer::create(PlayLayer* layer) {
    if (!layer) return nullptr;

    // The debug draw node is optional in normal gameplay (it is only needed
    // for hitbox/debug rendering). Requiring it made trajectory silently
    // disappear for players who had debug hitboxes disabled. Use the actual
    // level object layer first, then fall back to the debug node's parent.
    cocos2d::CCNode* parent = layer->m_objectLayer;
    if (!parent && layer->m_debugDrawNode)
        parent = layer->m_debugDrawNode->getParent();
    if (!parent && layer->m_player1)
        parent = layer->m_player1->getParent();
    if (!parent) {
        log::warn("Subbot trajectory: no valid level render parent");
        return nullptr;
    }

    auto* renderer = new Renderer();
    renderer->m_node = DrawNode::create();
    if (!renderer->m_node) {
        delete renderer;
        return nullptr;
    }

    renderer->m_node->retain();
    renderer->m_node->setID("subbot-trajectory-renderer");
    renderer->m_node->setPosition({0.f, 0.f});
    renderer->m_node->setVisible(true);
    renderer->m_node->disableDrawArea();
    renderer->m_node->setBlendFunc(ccBlendFunc{770, 771});
    renderer->m_parent = parent;
    renderer->m_parent->addChild(
        renderer->m_node,
        layer->m_uiLayer ? layer->m_uiLayer->getZOrder() + 10000 : 10000
    );
    log::info("Subbot trajectory renderer attached to level layer");
    return renderer;
}

Renderer::~Renderer() {
    if (m_node) {
        m_node->removeFromParentAndCleanup(true);
        CC_SAFE_RELEASE(m_node);
        m_node = nullptr;
    }
    m_parent = nullptr;
}

void Renderer::clear() {
    if (m_node) m_node->clear();
}

void Renderer::setVisible(bool visible) {
    if (m_node) m_node->setVisible(visible);
}

bool Renderer::visible() const {
    return m_node && m_node->isVisible();
}

CCPoint Renderer::convertPlayerPoint(PlayerObject* player, CCPoint point) const {
    if (!player || !m_parent) return point;
    const auto world = player->getParent()
        ? player->getParent()->convertToWorldSpace(point)
        : player->convertToWorldSpace(point);
    return m_parent->convertToNodeSpace(world);
}

CCRect Renderer::convertPlayerRect(PlayerObject* player, CCRect rect) const {
    if (!player || !m_parent) return rect;

    const auto bl = convertPlayerPoint(player, rect.origin);
    const auto br = convertPlayerPoint(player, {rect.getMaxX(), rect.getMinY()});
    const auto tr = convertPlayerPoint(player, {rect.getMaxX(), rect.getMaxY()});
    const auto tl = convertPlayerPoint(player, {rect.getMinX(), rect.getMaxY()});

    const float minX = std::min({bl.x, br.x, tr.x, tl.x});
    const float minY = std::min({bl.y, br.y, tr.y, tl.y});
    const float maxX = std::max({bl.x, br.x, tr.x, tl.x});
    const float maxY = std::max({bl.y, br.y, tr.y, tl.y});
    return CCRect(minX, minY, maxX - minX, maxY - minY);
}

static void drawRect(CCDrawNode* node, CCRect const& rect, ccColor4F color, float width) {
    node->drawRect(rect, {0.0, 0.0, 0.0, 0.0}, width, color);
}

static void drawRotatedRect(CCDrawNode* node, CCRect const& rect, float angle,
                            ccColor4F color, float width) {
    std::array<CCPoint, 4> vertices = {
        CCPoint{rect.getMinX(), rect.getMinY()},
        CCPoint{rect.getMaxX(), rect.getMinY()},
        CCPoint{rect.getMaxX(), rect.getMaxY()},
        CCPoint{rect.getMinX(), rect.getMaxY()}
    };

    for (auto& vertex : vertices) {
        vertex = vertex.rotateByAngle(
            {rect.getMidX(), rect.getMidY()},
            -CC_DEGREES_TO_RADIANS(angle)
        );
    }

    node->drawPolygon(
        vertices.data(),
        static_cast<unsigned int>(vertices.size()),
        {0.0, 0.0, 0.0, 0.0},
        width,
        color
    );
}

void Renderer::draw(std::vector<Path> const& paths, float minDist) {
    if (!m_node) return;
    m_node->clear();
    m_node->setVisible(true);

    for (auto const& path : paths) {
        if (path.points.empty()) continue;

        mergeClosePoints(path.points, minDist, m_merged);
        if (m_merged.size() == 1) {
            m_node->drawSegment(m_merged[0], m_merged[0], path.width, path.color);
        } else {
            for (size_t i = 1; i < m_merged.size(); i++) {
                m_node->drawSegment(
                    m_merged[i - 1], m_merged[i], path.width, path.color
                );
            }
        }

        if (!path.death) continue;
        const auto& death = *path.death;
        drawRotatedRect(m_node, death.rect, death.rotation, death.rotatedColor, death.width);
        drawRect(m_node, death.rect, death.color, death.width);
        drawRect(m_node, death.inner, death.innerColor, death.width);
    }
}

} // namespace subbot::trajectory
