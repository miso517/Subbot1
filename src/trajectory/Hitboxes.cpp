#include "Hitboxes.hpp"

#include "../Runtime.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace subbot::trajectory {

namespace {
constexpr std::size_t kMaxTrailUnits = 96;

constexpr ccColor4F kPlayerOuter = {1.0f, 0.78f, 0.16f, 0.98f};
constexpr ccColor4F kPlayerInner = {0.12f, 0.96f, 0.76f, 0.90f};
constexpr ccColor4F kPlayerRotated = {0.30f, 0.68f, 1.0f, 0.94f};
constexpr ccColor4F kSolid = {0.18f, 0.82f, 1.0f, 0.88f};
constexpr ccColor4F kPassable = {0.20f, 0.95f, 0.72f, 0.86f};
constexpr ccColor4F kHazard = {1.0f, 0.20f, 0.24f, 0.96f};
constexpr ccColor4F kInteractable = {0.78f, 0.48f, 1.0f, 0.90f};

void drawRect(CCDrawNode* node, CCRect const& rect, ccColor4F color, float width) {
    if (!node || rect.size.width <= 0.0f || rect.size.height <= 0.0f) return;
    node->drawRect(rect, {0.f, 0.f, 0.f, 0.f}, width, color);
}

void drawPoly(CCDrawNode* node, CCPoint const* points, unsigned count,
              ccColor4F color, float width) {
    if (!node || !points || count < 3) return;
    node->drawPolygon(points, count, {0.f, 0.f, 0.f, 0.f}, width, color);
}

bool isInteractable(GameObjectType type) {
    switch (type) {
        case GameObjectType::CustomRing:
        case GameObjectType::DashRing:
        case GameObjectType::DropRing:
        case GameObjectType::GravityDashRing:
        case GameObjectType::GravityRing:
        case GameObjectType::GreenRing:
        case GameObjectType::PinkJumpRing:
        case GameObjectType::RedJumpRing:
        case GameObjectType::SpiderOrb:
        case GameObjectType::YellowJumpRing:
        case GameObjectType::TeleportOrb:
        case GameObjectType::YellowJumpPad:
        case GameObjectType::PinkJumpPad:
        case GameObjectType::RedJumpPad:
        case GameObjectType::SpiderPad:
        case GameObjectType::GravityPad:
        case GameObjectType::TeleportPortal:
        case GameObjectType::NormalGravityPortal:
        case GameObjectType::InverseGravityPortal:
        case GameObjectType::GravityTogglePortal:
        case GameObjectType::MiniSizePortal:
        case GameObjectType::RegularSizePortal:
        case GameObjectType::CubePortal:
        case GameObjectType::ShipPortal:
        case GameObjectType::BallPortal:
        case GameObjectType::UfoPortal:
        case GameObjectType::WavePortal:
        case GameObjectType::SpiderPortal:
        case GameObjectType::SwingPortal:
        case GameObjectType::RobotPortal:
            return true;
        default:
            return false;
    }
}
} // namespace

HitboxRenderer::~HitboxRenderer() {
    shutdown();
}

HitboxRenderer& hitboxes() {
    static HitboxRenderer instance;
    return instance;
}

bool HitboxRenderer::init(PlayLayer* layer) {
    if (!layer || !layer->m_objectLayer) return false;
    if (m_initialized && m_layer == layer && m_container && m_drawNode) return true;

    shutdown();
    m_layer = layer;

    m_container = CCNode::create();
    if (!m_container) {
        shutdown();
        return false;
    }
    m_container->retain();
    m_container->setID("subbot-hitbox-container");

    auto* node = CCDrawNode::create();
    if (!node) {
        shutdown();
        return false;
    }
    node->setID("subbot-hitbox-draw-node");
    node->m_bUseArea = false;
    node->setBlendFunc(ccBlendFunc{770, 771});
    m_container->addChild(node, 0);
    m_drawNode = node;

    const int zOrder = layer->m_uiLayer ? layer->m_uiLayer->getZOrder() + 1 : 102;
    layer->addChild(m_container, zOrder);
    m_initialized = true;
    syncTransform();
    log::info("Subbot hitboxes attached to the PlayLayer render tree");
    return true;
}

void HitboxRenderer::syncTransform() {
    if (!m_layer || !m_layer->m_objectLayer || !m_container ||
        m_container->getParent() != m_layer) return;

    // Silicate uses this transform so hitboxes live in object-layer coordinates
    // while their draw container is rendered above the game objects.
    const auto objectToWorld = m_layer->m_objectLayer->nodeToWorldTransform();
    const auto worldToParent = m_layer->worldToNodeTransform();
    m_container->setAdditionalTransform(
        CCAffineTransformConcat(objectToWorld, worldToParent)
    );
}

void HitboxRenderer::drawPlayer(PlayerObject* player) {
    if (!m_drawNode || !player || player->m_isDead) return;

    const float zoom = std::max(0.1f, m_layer->m_gameState.m_cameraZoom);
    const float width = 1.25f / zoom;
    const auto outer = player->getObjectRect();
    const auto inner = player->getObjectRect(0.3f, 0.3f);

    if (auto* box = player->getOrientedBox()) {
        drawPoly(m_drawNode, box->m_corners.data(), 4, kPlayerRotated, width);
    }
    drawRect(m_drawNode, outer, kPlayerOuter, width);
    drawRect(m_drawNode, inner, kPlayerInner, width * 0.85f);
}

void HitboxRenderer::drawObjects() {
    if (!m_layer || !m_drawNode) return;

    auto& sections = m_layer->m_sections;
    const int firstX = std::max(0, m_layer->m_leftSectionIndex);
    const int lastX = std::min(
        m_layer->m_rightSectionIndex,
        static_cast<int>(sections.size()) - 1
    );

    for (int i = firstX; i <= lastX; ++i) {
        auto horizontal = sections[i];
        if (!horizontal || i >= static_cast<int>(m_layer->m_sectionSizes.size()))
            continue;

        const int firstY = std::max(0, m_layer->m_bottomSectionIndex);
        const int lastY = std::min(
            m_layer->m_topSectionIndex,
            static_cast<int>(horizontal->size()) - 1
        );
        for (int j = firstY; j <= lastY; ++j) {
            auto section = horizontal->at(j);
            if (!section || !m_layer->m_sectionSizes[i] ||
                j >= static_cast<int>(m_layer->m_sectionSizes[i]->size()))
                continue;

            const int count = std::min(
                m_layer->m_sectionSizes[i]->at(j),
                static_cast<int>(section->size())
            );
            for (int k = 0; k < count; ++k) {
                auto* object = section->at(k);
                if (!object || object->m_isGroupDisabled ||
                    !object->m_isActivated ||
                    object->m_objectType == GameObjectType::Decoration)
                    continue;

                if (object == m_layer->m_player1 || object == m_layer->m_player2)
                    continue;

                const auto type = object->m_objectType;
                const float zoom = std::max(
                    0.1f, m_layer->m_gameState.m_cameraZoom
                );
                const float width = 1.0f / zoom;

                if (type == GameObjectType::Solid) {
                    drawRect(m_drawNode, object->getObjectRect(),
                        object->m_isPassable ? kPassable : kSolid, width);
                    continue;
                }

                if (type == GameObjectType::Slope) {
                    const auto rect = object->getObjectRect();
                    std::array<CCPoint, 3> vertices = {
                        rect.origin,
                        CCPoint{rect.getMinX(), rect.getMaxY()},
                        CCPoint{rect.getMaxX(), rect.getMinY()}
                    };
                    const CCPoint topRight{rect.getMaxX(), rect.getMaxY()};
                    switch (object->m_slopeDirection) {
                        case 0: case 7: vertices[1] = topRight; break;
                        case 1: case 5: vertices[0] = topRight; break;
                        case 3: case 6: vertices[2] = topRight; break;
                        default: break;
                    }
                    drawPoly(m_drawNode, vertices.data(), 3,
                        object->m_slopeIsHazard ? kHazard :
                            (object->m_isPassable ? kPassable : kSolid), width);
                    continue;
                }

                const bool hazard = type == GameObjectType::Hazard ||
                    type == GameObjectType::AnimatedHazard;
                const auto color = hazard ? kHazard :
                    (isInteractable(type) ? kInteractable : kInteractable);

                const float radius = object->m_objectRadius *
                    std::max(object->m_scaleX, object->m_scaleY);
                if (hazard && radius > 0.0f) {
                    const auto segments = static_cast<unsigned>(
                        std::clamp(radius * 2.0f * std::sqrt(zoom), 12.0f, 96.0f)
                    );
                    m_drawNode->drawCircle(
                        object->getPosition(), radius,
                        {0.f, 0.f, 0.f, 0.f}, width, color, segments
                    );
                } else if (auto* box = object->getOrientedBox()) {
                    drawPoly(m_drawNode, box->m_corners.data(), 4, color, width);
                } else {
                    drawRect(m_drawNode, object->getObjectRect(), color, width);
                }
            }
        }
    }
}

void HitboxRenderer::clearTrail() {
    m_player1Trail.clear();
    m_player2Trail.clear();
}

void HitboxRenderer::update(PlayLayer* layer, float dt) {
    if (!layer) return;
    if (!m_initialized || m_layer != layer) {
        if (!init(layer)) return;
    }
    if (!m_drawNode || !m_container) return;

    m_drawNode->clear();
    syncTransform();

    auto& settings = subbot::state();
    if (!settings.hitboxesEnabled) {
        clearTrail();
        return;
    }

    if (settings.hitboxTrailEnabled && dt > 0.0f) {
        auto append = [](std::deque<TrailUnit>& trail, PlayerObject* player) {
            if (!player) return;
            TrailUnit unit{};
            unit.outer = player->getObjectRect();
            unit.inner = player->getObjectRect(0.3f, 0.3f);
            if (auto* box = player->getOrientedBox()) {
                unit.rotated = box->m_corners;
                unit.hasRotated = true;
            }
            trail.push_back(unit);
            while (trail.size() > kMaxTrailUnits) trail.pop_front();
        };
        append(m_player1Trail, layer->m_player1);
        append(m_player2Trail, layer->m_player2);
    } else if (!settings.hitboxTrailEnabled) {
        clearTrail();
    }

    if (settings.objectHitboxesEnabled) drawObjects();

    auto drawTrail = [&](std::deque<TrailUnit> const& trail) {
        const auto total = std::max<std::size_t>(1, trail.size());
        std::size_t index = 0;
        for (auto const& unit : trail) {
            const float alpha = 0.08f + 0.42f *
                (static_cast<float>(++index) / static_cast<float>(total));
            const auto outerColor = ccc4f(1.0f, 0.72f, 0.12f, alpha);
            const auto innerColor = ccc4f(0.12f, 0.90f, 0.80f, alpha * 0.8f);
            drawRect(m_drawNode, unit.outer, outerColor, 0.8f);
            drawRect(m_drawNode, unit.inner, innerColor, 0.65f);
            if (unit.hasRotated) {
                const auto rotatedColor = ccc4f(0.28f, 0.62f, 1.0f, alpha);
                drawPoly(m_drawNode, unit.rotated.data(), 4, rotatedColor, 0.7f);
            }
        }
    };
    if (settings.hitboxTrailEnabled) {
        drawTrail(m_player1Trail);
        drawTrail(m_player2Trail);
    }

    drawPlayer(layer->m_player1);
    if (layer->m_gameState.m_isDualMode) drawPlayer(layer->m_player2);
}

void HitboxRenderer::shutdown() {
    if (m_container) {
        m_container->removeFromParentAndCleanup(true);
        m_container->release();
        m_container = nullptr;
    }
    m_drawNode = nullptr;
    m_layer = nullptr;
    clearTrail();
    m_initialized = false;
}

} // namespace subbot::trajectory
