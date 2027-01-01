#include "Hitboxes.hpp"

#include "../Runtime.hpp"

#include <Geode/binding/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <Geode/cocos/CCDirector.h>

using namespace geode::prelude;

namespace subbot::trajectory {

class Hitboxes::DrawNode final : public CCDrawNode {
public:
    static DrawNode* create() {
        auto* node = new DrawNode();
        if (node && node->init()) {
            node->autorelease();
            node->m_bUseArea = false;
            node->setBlendFunc(ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            return node;
        }
        CC_SAFE_DELETE(node);
        return nullptr;
    }
};

class Hitboxes::Container final : public CCNode {
public:
    static Container* create(Hitboxes* owner, GJBaseGameLayer* layer) {
        auto* node = new Container();
        if (node && node->init() && owner && layer) {
            node->m_owner = owner;
            node->m_layer = layer;
            node->autorelease();
            return node;
        }
        CC_SAFE_DELETE(node);
        return nullptr;
    }

    GJBaseGameLayer* gameLayer() const { return m_layer; }

    void visit() override {
        if (m_owner && m_layer && m_layer->isRunning()) {
            m_owner->draw(m_layer);
        }
        CCNode::visit();
    }

private:
    Hitboxes* m_owner = nullptr;
    GJBaseGameLayer* m_layer = nullptr;
};

namespace {

constexpr ccColor4F kP1Outer{0.10f, 0.78f, 1.00f, 0.98f};
constexpr ccColor4F kP1Inner{0.20f, 0.96f, 0.82f, 0.90f};
constexpr ccColor4F kP1Rotated{0.44f, 0.82f, 1.00f, 0.94f};
constexpr ccColor4F kP1Circle{0.72f, 0.90f, 1.00f, 0.90f};
constexpr ccColor4F kP2Outer{1.00f, 0.57f, 0.16f, 0.98f};
constexpr ccColor4F kP2Inner{1.00f, 0.82f, 0.34f, 0.90f};
constexpr ccColor4F kP2Rotated{1.00f, 0.70f, 0.26f, 0.94f};
constexpr ccColor4F kP2Circle{1.00f, 0.88f, 0.48f, 0.90f};
constexpr ccColor4F kSolid{0.24f, 0.56f, 1.00f, 0.92f};
constexpr ccColor4F kPassable{0.08f, 0.88f, 0.88f, 0.92f};
constexpr ccColor4F kHazard{1.00f, 0.19f, 0.28f, 0.98f};
constexpr ccColor4F kInteractable{1.00f, 0.72f, 0.20f, 0.92f};
constexpr ccColor4F kActive{0.42f, 1.00f, 0.58f, 0.98f};

ccColor4F withAlpha(ccColor4F color, float alpha) {
    color.a *= alpha;
    return color;
}

void drawRect(CCDrawNode* node, CCRect const& rect,
              ccColor4F line, float width, float fillAlpha = 0.0f) {
    if (!node || rect.size.width <= 0.f || rect.size.height <= 0.f) return;
    node->drawRect(rect, withAlpha(line, fillAlpha), width, line);
}

void drawPolygon(CCDrawNode* node, std::array<CCPoint, 4> points,
                 ccColor4F line, float width, float fillAlpha = 0.0f) {
    if (!node) return;
    node->drawPolygon(
        points.data(), static_cast<unsigned int>(points.size()),
        withAlpha(line, fillAlpha), width, line
    );
}

void drawTriangle(CCDrawNode* node, std::array<CCPoint, 3> points,
                  ccColor4F line, float width, float fillAlpha = 0.0f) {
    if (!node) return;
    node->drawPolygon(
        points.data(), static_cast<unsigned int>(points.size()),
        withAlpha(line, fillAlpha), width, line
    );
}

void syncNodeToObjectLayer(CCNode* node, CCNode* objectLayer) {
    if (!node || !objectLayer || !node->getParent()) return;
    const auto objectToWorld = objectLayer->nodeToWorldTransform();
    const auto worldToParent = node->getParent()->worldToNodeTransform();
    node->setAdditionalTransform(
        CCAffineTransformConcat(objectToWorld, worldToParent)
    );
}

template <class Callback>
void iterateVisibleObjects(GJBaseGameLayer* layer, Callback&& callback) {
    if (!layer) return;
    const auto& sections = layer->m_sections;
    if (sections.empty()) return;

    const int left = std::max(0, layer->m_leftSectionIndex);
    const int right = std::min(
        layer->m_rightSectionIndex,
        static_cast<int>(sections.size()) - 1
    );

    for (int i = left; i <= right; ++i) {
        auto* horizontal = sections[i];
        if (!horizontal || i >= static_cast<int>(layer->m_sectionSizes.size()) ||
            !layer->m_sectionSizes[i]) {
            continue;
        }

        const int bottom = std::max(0, layer->m_bottomSectionIndex);
        const int top = std::min(
            layer->m_topSectionIndex,
            static_cast<int>(horizontal->size()) - 1
        );
        const int sizeTop = std::min(
            top, static_cast<int>(layer->m_sectionSizes[i]->size()) - 1
        );

        for (int j = bottom; j <= sizeTop; ++j) {
            auto* section = horizontal->at(j);
            if (!section) continue;

            const int count = std::min(
                static_cast<int>(section->size()),
                layer->m_sectionSizes[i]->at(j)
            );
            for (int k = 0; k < count; ++k) {
                if (auto* object = section->at(k)) callback(object);
            }
        }
    }
}

cocos2d::CCRect objectSpaceViewport(cocos2d::CCNode* objectLayer) {
    if (!objectLayer) return {};
    auto* director = CCDirector::sharedDirector();
    if (!director) return {};

    const auto size = director->getWinSize();
    const auto worldToObject = objectLayer->worldToNodeTransform();
    const std::array<CCPoint, 4> corners = {
        CCPointApplyAffineTransform({0.f, 0.f}, worldToObject),
        CCPointApplyAffineTransform({size.width, 0.f}, worldToObject),
        CCPointApplyAffineTransform({0.f, size.height}, worldToObject),
        CCPointApplyAffineTransform({size.width, size.height}, worldToObject)
    };

    float minX = corners[0].x;
    float maxX = corners[0].x;
    float minY = corners[0].y;
    float maxY = corners[0].y;
    for (auto const& corner : corners) {
        minX = std::min(minX, corner.x);
        maxX = std::max(maxX, corner.x);
        minY = std::min(minY, corner.y);
        maxY = std::max(maxY, corner.y);
    }
    return CCRect(minX, minY, maxX - minX, maxY - minY);
}

int hitboxContainerZOrder(GJBaseGameLayer* layer) {
    // Silicate inserts its overlay immediately above the level's UI container.
    return layer && layer->m_uiLayer ? layer->m_uiLayer->getZOrder() + 1 : 102;
}

} // namespace

Hitboxes::~Hitboxes() {
    destroy();
}

void Hitboxes::init(GJBaseGameLayer* layer) {
    destroy();
    if (!layer || !layer->m_objectLayer) return;

    m_container = Container::create(this, layer);
    if (!m_container) return;
    m_container->retain();
    m_container->setID("subbot-hitbox-container");

    m_drawNode = DrawNode::create();
    m_trailNode = DrawNode::create();
    if (!m_drawNode || !m_trailNode) {
        destroy();
        return;
    }

    m_drawNode->setID("subbot-hitboxes");
    m_trailNode->setID("subbot-hitbox-trail");
    m_container->addChild(m_trailNode, 0);
    m_container->addChild(m_drawNode, 2);

    m_gameLayer = layer;
    layer->addChild(m_container, hitboxContainerZOrder(layer));
    syncToObjectLayer();
    m_initialized = true;
}

void Hitboxes::attach(GJBaseGameLayer* layer) {
    if (!m_initialized || !m_container || !layer ||
        m_container->gameLayer() != layer || m_container->getParent() ||
        !layer->isRunning() || !layer->m_objectLayer) {
        return;
    }
    layer->addChild(m_container, hitboxContainerZOrder(layer));
    syncToObjectLayer();
}

void Hitboxes::syncToObjectLayer() {
    if (!m_container || !m_gameLayer || !m_gameLayer->m_objectLayer) return;
    syncNodeToObjectLayer(m_container, m_gameLayer->m_objectLayer);
}

void Hitboxes::saveToTrail(GJBaseGameLayer* layer, float dt) {
    const auto& settings = subbot::state();
    if (!m_initialized || !layer || !settings.hitboxesEnabled ||
        !settings.hitboxTrailEnabled || layer->m_levelEndAnimationStarted ||
        !std::isfinite(dt) || dt <= 0.f) {
        return;
    }

    PlayerObject* players[] = {layer->m_player1, layer->m_player2};
    for (std::size_t i = 0; i < 2; ++i) {
        auto* player = players[i];
        if (!player || player->m_isDead) continue;

        TrailUnit unit{};
        unit.rect = player->getObjectRect();
        unit.inner = player->getObjectRect(0.3f, 0.3f);
        if (auto* box = player->getOrientedBox()) {
            unit.rotated = box->m_corners;
            unit.hasRotated = true;
        }

        auto& trail = m_trails[i];
        trail.push_back(unit);
        while (trail.size() > kTrailLimit) trail.pop_front();
    }
}

void Hitboxes::clearTrail() {
    for (auto& trail : m_trails) trail.clear();
}

void Hitboxes::drawTrail(GJBaseGameLayer* layer) {
    if (!m_trailNode || !layer) return;
    const float zoom = std::max(0.1f, layer->m_gameState.m_cameraZoom);
    const float width = 0.55f / zoom;

    const auto viewport = objectSpaceViewport(m_gameLayer->m_objectLayer);
    const float minX = viewport.getMinX();
    const float maxX = viewport.getMaxX();
    const float minY = viewport.getMinY();
    const float maxY = viewport.getMaxY();

    auto* director = CCDirector::sharedDirector();
    const auto screen = director->getWinSize();
    const auto pixels = director->getWinSizeInPixels();
    const float pixelRatio = std::max(
        pixels.width / std::max(1.f, screen.width),
        pixels.height / std::max(1.f, screen.height)
    );
    const auto objectToWorld = m_gameLayer->m_objectLayer->nodeToWorldTransform();

    for (std::size_t playerIndex = 0; playerIndex < m_trails.size(); ++playerIndex) {
        const auto& trail = m_trails[playerIndex];
        const ccColor4F color = playerIndex == 0 ? kP1Outer : kP2Outer;
        bool hasLastPixel = false;
        int lastPixelX = 0;
        int lastPixelY = 0;

        for (std::size_t i = 0; i < trail.size(); ++i) {
            const auto& unit = trail[i];
            if (unit.rect.getMaxX() < minX || unit.rect.getMinX() > maxX ||
                unit.rect.getMinY() > maxY || unit.rect.getMaxY() < minY) {
                continue;
            }

            // Match Silicate's pixel-collapse optimization: consecutive trail
            // samples mapping to one screen pixel are visually identical.
            const auto screenPosition = CCPointApplyAffineTransform(
                {unit.rect.getMidX(), unit.rect.getMidY()}, objectToWorld
            );
            const int pixelX = static_cast<int>(
                std::floor(screenPosition.x * pixelRatio)
            );
            const int pixelY = static_cast<int>(
                std::floor(screenPosition.y * pixelRatio)
            );
            if (hasLastPixel && pixelX == lastPixelX && pixelY == lastPixelY)
                continue;
            hasLastPixel = true;
            lastPixelX = pixelX;
            lastPixelY = pixelY;

            const float fade = 0.035f + 0.36f *
                (static_cast<float>(i + 1) /
                 static_cast<float>(std::max<std::size_t>(1, trail.size())));
            const auto line = withAlpha(color, fade);
            drawRect(m_trailNode, unit.rect, line, width);
            drawRect(
                m_trailNode, unit.inner,
                withAlpha(color, fade * 0.65f), width * 0.75f
            );
            if (unit.hasRotated) {
                auto rotated = unit.rotated;
                drawPolygon(m_trailNode, rotated, line, width * 0.75f);
            }

            const float radius = unit.rect.size.width * 0.5f;
            if (radius > 0.f) {
                const auto segments = static_cast<unsigned int>(std::clamp(
                    std::max(radius, 8.f) * 2.f * std::sqrt(zoom),
                    16.f, 96.f
                ));
                m_trailNode->drawCircle(
                    {unit.rect.getMidX(), unit.rect.getMidY()},
                    radius, {0.f, 0.f, 0.f, 0.f},
                    width * 0.62f, withAlpha(color, fade * 0.82f),
                    segments
                );
            }
        }
    }
}

void Hitboxes::drawPlayer(PlayerObject* player, bool player2) {
    if (!m_drawNode || !player) return;

    const auto outer = player->m_isDead
        ? kHazard : (player2 ? kP2Outer : kP1Outer);
    const auto inner = player2 ? kP2Inner : kP1Inner;
    const auto rotated = player2 ? kP2Rotated : kP1Rotated;
    const auto circle = player2 ? kP2Circle : kP1Circle;

    const float zoom = m_gameLayer
        ? std::max(0.1f, m_gameLayer->m_gameState.m_cameraZoom) : 1.f;
    const float width = 0.85f / zoom;
    const auto rect = player->getObjectRect();

    // Silicate player categories: rotated OBB, outer AABB, inner AABB, circle.
    if (auto* box = player->getOrientedBox()) {
        auto corners = box->m_corners;
        drawPolygon(m_drawNode, corners, rotated, width, 0.025f);
    }
    drawRect(m_drawNode, rect, outer, width, 0.025f);
    drawRect(m_drawNode, player->getObjectRect(0.3f, 0.3f), inner, width * 0.78f);

    const float radius = rect.size.width * 0.5f;
    if (radius > 0.f) {
        const auto segments = static_cast<unsigned int>(std::clamp(
            std::max(radius, 8.f) * 2.f * std::sqrt(zoom), 16.f, 96.f
        ));
        m_drawNode->drawCircle(
            player->getPosition(), radius, {0.f, 0.f, 0.f, 0.f},
            width * 0.65f, circle, segments
        );
    }
}

void Hitboxes::drawObjects(GJBaseGameLayer* layer) {
    if (!m_drawNode || !layer || !subbot::state().objectHitboxesEnabled) return;

    const float zoom = std::max(0.1f, layer->m_gameState.m_cameraZoom);
    const float width = 0.68f / zoom;

    iterateVisibleObjects(layer, [&](GameObject* object) {
        if (!object || object == layer->m_player1 || object == layer->m_player2 ||
            object->m_isGroupDisabled || !object->m_isActivated ||
            object->m_objectType == GameObjectType::Decoration) {
            return;
        }

        const bool wasRectDirty = object->m_isObjectRectDirty;
        const bool wasBoxOffset = object->m_boxOffsetCalculated;
        const auto rect = object->getObjectRect();
        if (rect.size.width <= 0.f || rect.size.height <= 0.f) {
            object->m_isObjectRectDirty = wasRectDirty;
            object->m_boxOffsetCalculated = wasBoxOffset;
            return;
        }

        switch (object->m_objectType) {
            case GameObjectType::Solid: {
                const auto color = object->m_isPassable ? kPassable : kSolid;
                drawRect(m_drawNode, rect, color, width, 0.035f);
                break;
            }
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
                const auto color = object->m_slopeIsHazard
                    ? kHazard : (object->m_isPassable ? kPassable : kSolid);
                drawTriangle(m_drawNode, vertices, color, width, 0.035f);
                break;
            }
            case GameObjectType::Hazard:
            case GameObjectType::AnimatedHazard: {
                const float radius = object->m_objectRadius *
                    std::max(object->m_scaleX, object->m_scaleY);
                if (radius > 0.f) {
                    const auto segments = static_cast<unsigned int>(std::clamp(
                        std::max(radius, 8.f) * 2.f * std::sqrt(zoom), 16.f, 96.f
                    ));
                    m_drawNode->drawCircle(
                        object->getPosition(), radius, withAlpha(kHazard, 0.035f),
                        width, kHazard, segments
                    );
                } else if (auto* box = object->getOrientedBox()) {
                    auto corners = box->m_corners;
                    drawPolygon(m_drawNode, corners, kHazard, width, 0.035f);
                } else {
                    drawRect(m_drawNode, rect, kHazard, width, 0.035f);
                }
                break;
            }
            default: {
                // Rings/orbs/pads/portals and effect objects use a separate
                // interactable color; active ring overlap is called out green.
                bool active = false;
                auto* objectBox = object->getOrientedBox();
                auto overlapsPlayer = [&](PlayerObject* player) {
                    if (!player || !objectBox) return false;
                    auto* playerBox = player->getOrientedBox();
                    return playerBox && objectBox->overlaps(playerBox);
                };

                if (auto* player = layer->m_player1) {
                    active = (player->m_touchingRings &&
                        player->m_touchingRings->containsObject(object)) ||
                        overlapsPlayer(player);
                }
                if (!active && layer->m_gameState.m_isDualMode && layer->m_player2) {
                    active = (layer->m_player2->m_touchingRings &&
                        layer->m_player2->m_touchingRings->containsObject(object)) ||
                        overlapsPlayer(layer->m_player2);
                }

                const auto color = active ? kActive : kInteractable;
                if (objectBox) {
                    auto corners = objectBox->m_corners;
                    drawPolygon(m_drawNode, corners, color, width, 0.025f);
                } else {
                    drawRect(m_drawNode, rect, color, width, 0.025f);
                }
                break;
            }
        }

        // getObjectRect/getOrientedBox can mark the object's caches dirty.
        // The overlay is observational only and must not alter physics state.
        object->m_isObjectRectDirty = wasRectDirty;
        object->m_boxOffsetCalculated = wasBoxOffset;
    });
}

void Hitboxes::draw(GJBaseGameLayer* layer) {
    if (!m_initialized || !m_drawNode || !m_trailNode || !layer) return;

    m_drawNode->clear();
    m_trailNode->clear();
    const auto& settings = subbot::state();
    if (!settings.hitboxesEnabled && !settings.objectHitboxesEnabled) {
        clearTrail();
        return;
    }

    syncToObjectLayer();
    if (settings.hitboxesEnabled && settings.hitboxTrailEnabled) drawTrail(layer);
    else clearTrail();

    if (settings.objectHitboxesEnabled) drawObjects(layer);
    if (settings.hitboxesEnabled) {
        drawPlayer(layer->m_player1, false);
        if (layer->m_gameState.m_isDualMode)
            drawPlayer(layer->m_player2, true);
    }
}

void Hitboxes::destroy() {
    if (!m_initialized && !m_container) return;
    if (m_container) {
        m_container->removeFromParent();
        CC_SAFE_RELEASE_NULL(m_container);
    }
    m_drawNode = nullptr;
    m_trailNode = nullptr;
    m_gameLayer = nullptr;
    m_initialized = false;
    clearTrail();
}

} // namespace subbot::trajectory
