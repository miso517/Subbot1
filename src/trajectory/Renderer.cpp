#include "Renderer.hpp"
#include "../Runtime.hpp"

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

    // Match Silicate's actual renderer parent: the debug draw node's parent.
    // Drawn points are in object-layer space, so the additional transform
    // below maps them into this render parent on every draw.
    cocos2d::CCNode* parent = layer->m_debugDrawNode
        ? layer->m_debugDrawNode->getParent() : nullptr;
    if (!parent) parent = layer->m_objectLayer;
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
    renderer->m_node->setBlendFunc(ccBlendFunc{770, 771});
    renderer->m_parent = parent;
    renderer->m_objectLayer = layer->m_objectLayer;
    renderer->m_parent->addChild(
        renderer->m_node,
        layer->m_uiLayer ? layer->m_uiLayer->getZOrder() + 10000 : 10000
    );
    renderer->syncToObjectLayer();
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
    m_objectLayer = nullptr;
}

void Renderer::syncToObjectLayer() {
    if (!m_node || !m_parent || !m_objectLayer) return;

    const auto objectToWorld = m_objectLayer->nodeToWorldTransform();
    const auto worldToParent = m_parent->worldToNodeTransform();
    m_node->setAdditionalTransform(
        cocos2d::CCAffineTransformConcat(objectToWorld, worldToParent)
    );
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
    // Prediction points and hitboxes are stored in object-layer space. The
    // DrawNode's additional transform maps that space into its render parent.
    return m_objectLayer
        ? m_objectLayer->convertToNodeSpace(world)
        : m_parent->convertToNodeSpace(world);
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

static void drawPlayerHitboxes(
    CCDrawNode* node, PlayerObject* player, float width, bool player2 = false
) {
    if (!node || !player) return;

    const ccColor4F outer = player->m_isDead
        ? ccc4f(1.0f, 0.18f, 0.64f, 0.96f)
        : (player2 ? ccc4f(1.0f, 0.64f, 0.18f, 0.96f)
                   : ccc4f(1.0f, 0.24f, 0.30f, 0.96f));
    const ccColor4F inner = player2
        ? ccc4f(1.0f, 0.82f, 0.36f, 0.92f)
        : ccc4f(0.18f, 0.62f, 1.0f, 0.92f);
    const ccColor4F rotated = player2
        ? ccc4f(1.0f, 0.78f, 0.30f, 0.92f)
        : ccc4f(0.18f, 0.92f, 0.78f, 0.92f);
    const ccColor4F circle = player2
        ? ccc4f(1.0f, 0.90f, 0.42f, 0.88f)
        : ccc4f(0.54f, 0.80f, 1.0f, 0.88f);

    const auto rect = player->getObjectRect();
    node->drawRect(rect, {0.f, 0.f, 0.f, 0.f}, width, outer);
    node->drawRect(player->getObjectRect(0.3f, 0.3f),
        {0.f, 0.f, 0.f, 0.f}, width * 0.8f, inner);

    if (auto* box = player->getOrientedBox()) {
        node->drawPolygon(
            box->m_corners.data(), 4,
            {0.f, 0.f, 0.f, 0.f}, width, rotated
        );
    }

    const float radius = rect.size.width * 0.5f;
    if (radius > 0.f) {
        const auto segments = static_cast<unsigned int>(std::clamp(
            std::max(radius, 8.f) * 2.f *
                std::sqrt(std::max(0.1f, PlayLayer::get()
                    ? PlayLayer::get()->m_gameState.m_cameraZoom : 1.f)),
            16.f, 96.f
        ));
        node->drawCircle(
            player->getPosition(), radius,
            {0.f, 0.f, 0.f, 0.f}, width * 0.65f, circle, segments
        );
    }
}

static void drawLevelHitboxes(CCDrawNode* node, GJBaseGameLayer* layer, float width) {
    if (!node || !layer || !layer->m_objectLayer) return;

    const ccColor4F solid = ccc4f(0.22f, 0.68f, 1.0f, 0.78f);
    const ccColor4F passable = ccc4f(0.15f, 0.90f, 0.88f, 0.80f);
    const ccColor4F hazard = ccc4f(1.0f, 0.20f, 0.24f, 0.92f);
    const ccColor4F interactable = ccc4f(1.0f, 0.77f, 0.20f, 0.82f);

    auto& sections = layer->m_sections;
    const int left = std::max(0, layer->m_leftSectionIndex);
    const int right = std::min(
        layer->m_rightSectionIndex, static_cast<int>(sections.size()) - 1
    );
    for (int i = left; i <= right; ++i) {
        auto* horizontal = sections[i];
        if (!horizontal || i >= static_cast<int>(layer->m_sectionSizes.size()) ||
            !layer->m_sectionSizes[i]) continue;

        const int bottom = std::max(0, layer->m_bottomSectionIndex);
        const int top = std::min(
            layer->m_topSectionIndex, static_cast<int>(horizontal->size()) - 1
        );
        const int sectionSizeTop = std::min(
            top, static_cast<int>(layer->m_sectionSizes[i]->size()) - 1
        );
        for (int j = bottom; j <= sectionSizeTop; ++j) {
            auto* section = horizontal->at(j);
            if (!section) continue;

            const int count = std::min(
                static_cast<int>(section->size()),
                layer->m_sectionSizes[i]->at(j)
            );
            for (int k = 0; k < count; ++k) {
                auto* object = section->at(k);
                if (!object || object == layer->m_player1 ||
                    object == layer->m_player2 || object->m_isGroupDisabled ||
                    !object->m_isActivated ||
                    object->m_objectType == GameObjectType::Decoration)
                    continue;

                const auto rect = object->getObjectRect();
                switch (object->m_objectType) {
                    case GameObjectType::Solid:
                        node->drawRect(rect, {0.f, 0.f, 0.f, 0.f}, width,
                            object->m_isPassable ? passable : solid);
                        break;
                    case GameObjectType::Slope: {
                        std::array<CCPoint, 3> vertices = {
                            rect.origin,
                            CCPoint{rect.getMinX(), rect.getMaxY()},
                            CCPoint{rect.getMaxX(), rect.getMinY()}
                        };
                        const CCPoint maximum{rect.getMaxX(), rect.getMaxY()};
                        switch (object->m_slopeDirection) {
                            case 0:
                            case 7: vertices[1] = maximum; break;
                            case 1:
                            case 5: vertices[0] = maximum; break;
                            case 3:
                            case 6: vertices[2] = maximum; break;
                            default: break;
                        }
                        node->drawPolygon(
                            vertices.data(), 3, {0.f, 0.f, 0.f, 0.f},
                            width, object->m_slopeIsHazard ? hazard :
                                (object->m_isPassable ? passable : solid)
                        );
                        break;
                    }
                    case GameObjectType::Hazard:
                    case GameObjectType::AnimatedHazard: {
                        const float radius = object->m_objectRadius *
                            std::max(object->m_scaleX, object->m_scaleY);
                        if (radius > 0.f) {
                            const auto segments = static_cast<unsigned int>(
                                std::max(16.f, radius * 2.f *
                                    std::sqrt(std::max(0.1f, layer->m_gameState.m_cameraZoom)))
                            );
                            node->drawCircle(
                                object->getPosition(), radius,
                                {0.f, 0.f, 0.f, 0.f}, width, hazard, segments
                            );
                        } else if (auto* box = object->getOrientedBox()) {
                            node->drawPolygon(
                                box->m_corners.data(), 4,
                                {0.f, 0.f, 0.f, 0.f}, width, hazard
                            );
                        } else {
                            node->drawRect(rect, {0.f, 0.f, 0.f, 0.f}, width, hazard);
                        }
                        break;
                    }
                    default: {
                        // The Silicate hitbox port marks effect/ring/orb
                        // objects as interactables, including their rotated OBB.
                        if (auto* box = object->getOrientedBox()) {
                            node->drawPolygon(
                                box->m_corners.data(), 4,
                                {0.f, 0.f, 0.f, 0.f}, width, interactable
                            );
                        } else {
                            node->drawRect(rect, {0.f, 0.f, 0.f, 0.f},
                                width, interactable);
                        }
                        break;
                    }
                }
            }
        }
    }
}

void Renderer::captureHitboxTrail(GJBaseGameLayer* gameLayer, float dt) {
    if (!gameLayer || !m_objectLayer || !subbot::state().hitboxTrailEnabled) {
        for (auto& trail : m_hitboxTrail) trail.clear();
        m_hitboxTrailAccumulator = 0.f;
        return;
    }

    m_hitboxTrailAccumulator += std::clamp(dt, 0.f, 0.25f);
    constexpr float kSampleInterval = 1.f / 30.f;
    if (m_hitboxTrailAccumulator < kSampleInterval) return;
    m_hitboxTrailAccumulator = std::fmod(m_hitboxTrailAccumulator, kSampleInterval);

    PlayerObject* players[] = {gameLayer->m_player1, gameLayer->m_player2};
    constexpr std::size_t kMaxSamples = 180; // six seconds at 30 Hz
    for (std::size_t i = 0; i < 2; ++i) {
        auto* player = players[i];
        if (!player || player->m_isDead) continue;

        HitboxTrailSample sample{};
        sample.outer = player->getObjectRect();
        sample.inner = player->getObjectRect(0.3f, 0.3f);
        if (auto* box = player->getOrientedBox()) {
            sample.oriented = box->m_corners;
            sample.hasOriented = true;
        }
        auto& trail = m_hitboxTrail[i];
        trail.push_back(sample);
        while (trail.size() > kMaxSamples) trail.pop_front();
    }
}

void Renderer::drawHitboxTrail(float zoom) {
    if (!m_node) return;
    const float width = 0.55f / std::max(0.1f, zoom);

    for (std::size_t playerIndex = 0; playerIndex < m_hitboxTrail.size(); ++playerIndex) {
        const auto& trail = m_hitboxTrail[playerIndex];
        const ccColor4F base = playerIndex == 0
            ? ccc4f(0.10f, 0.82f, 1.0f, 1.0f)
            : ccc4f(1.0f, 0.58f, 0.16f, 1.0f);
        for (std::size_t i = 0; i < trail.size(); ++i) {
            const auto& sample = trail[i];
            const float fade = 0.06f + 0.38f *
                (static_cast<float>(i + 1) /
                 static_cast<float>(std::max<std::size_t>(1, trail.size())));
            const ccColor4F outer = ccc4f(base.r, base.g, base.b, fade);
            const ccColor4F inner = ccc4f(base.r, base.g, base.b, fade * 0.65f);
            m_node->drawRect(
                sample.outer, {0.f, 0.f, 0.f, 0.f}, width, outer
            );
            m_node->drawRect(
                sample.inner, {0.f, 0.f, 0.f, 0.f}, width * 0.72f, inner
            );
            if (sample.hasOriented) {
                auto oriented = sample.oriented;
                m_node->drawPolygon(
                    oriented.data(), 4,
                    {0.f, 0.f, 0.f, 0.f}, width * 0.72f, outer
                );
            }
        }
    }
}

void Renderer::draw(
    std::vector<Path> const& paths,
    float minDist,
    GJBaseGameLayer* gameLayer,
    bool drawHitboxes,
    bool drawHitboxTrailEnabled,
    float dt
) {
    if (!m_node) return;
    syncToObjectLayer();
    m_node->clear();
    m_node->setVisible(true);

    const float zoom = gameLayer
        ? std::max(0.1f, gameLayer->m_gameState.m_cameraZoom) : 1.f;
    if (drawHitboxes && gameLayer) {
        if (drawHitboxTrailEnabled) captureHitboxTrail(gameLayer, dt);
        else for (auto& trail : m_hitboxTrail) trail.clear();

        if (drawHitboxTrailEnabled) drawHitboxTrail(zoom);

        const float hitboxWidth = 0.65f / zoom;
        if (subbot::state().objectHitboxesEnabled)
            drawLevelHitboxes(m_node, gameLayer, hitboxWidth);
        drawPlayerHitboxes(m_node, gameLayer->m_player1, hitboxWidth, false);
        if (gameLayer->m_gameState.m_isDualMode)
            drawPlayerHitboxes(m_node, gameLayer->m_player2, hitboxWidth, true);
    } else {
        for (auto& trail : m_hitboxTrail) trail.clear();
    }

    for (auto const& path : paths) {
        if (path.points.empty()) continue;

        mergeClosePoints(path.points, minDist, m_merged);
        const ccColor4F glow = ccc4f(
            path.color.r, path.color.g, path.color.b, path.color.a * 0.20f
        );
        if (m_merged.size() == 1) {
            m_node->drawSegment(
                m_merged[0], m_merged[0], path.width * 2.8f, glow
            );
            m_node->drawSegment(m_merged[0], m_merged[0], path.width, path.color);
        } else {
            // Silicate's line renderer is outline-only. Render a diffuse outer
            // pass first, then the crisp core pass for better contrast.
            for (size_t i = 1; i < m_merged.size(); i++) {
                m_node->drawSegment(
                    m_merged[i - 1], m_merged[i], path.width * 2.8f, glow
                );
            }
            for (size_t i = 1; i < m_merged.size(); i++) {
                m_node->drawSegment(
                    m_merged[i - 1], m_merged[i], path.width, path.color
                );
            }
            const auto endpoint = m_merged.back();
            const float markerRadius = std::max(2.0f, path.width * 1.35f);
            const auto markerSegments = static_cast<unsigned int>(
                std::clamp(markerRadius * 5.f, 12.f, 40.f)
            );
            m_node->drawCircle(
                endpoint, markerRadius,
                ccc4f(path.color.r, path.color.g, path.color.b, path.color.a * 0.20f),
                std::max(0.8f, path.width * 0.55f),
                path.color, markerSegments
            );
        }

        if (!path.death) continue;
        const auto& death = *path.death;
        drawRotatedRect(m_node, death.rect, death.rotation, death.rotatedColor, death.width);
        drawRect(m_node, death.rect, death.color, death.width);
        drawRect(m_node, death.inner, death.innerColor, death.width);
    }
}

} // namespace subbot::trajectory
