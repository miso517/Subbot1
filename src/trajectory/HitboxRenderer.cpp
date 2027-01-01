#include "HitboxRenderer.hpp"

#include "../Runtime.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace subbot::trajectory {

namespace {
constexpr std::size_t kMaxTrailSamples = 360;

ccColor4F withAlpha(ccColor4F color, float alpha) {
    color.a *= alpha;
    return color;
}

void drawLineRect(CCDrawNode* node, CCRect const& rect,
                  ccColor4F color, float width) {
    if (!node || rect.size.width <= 0.f || rect.size.height <= 0.f) return;
    node->drawRect(rect, ccc4f(0.f, 0.f, 0.f, 0.f), width, color);
}

void drawOriented(CCDrawNode* node, std::array<CCPoint, 4> const& corners,
                  ccColor4F color, float width, float fillAlpha = 0.f) {
    if (!node) return;
    node->drawPolygon(
        corners.data(),
        static_cast<unsigned int>(corners.size()),
        withAlpha(color, fillAlpha),
        width,
        color
    );
}

void iterateVisibleObjects(PlayLayer* layer, auto&& callback) {
    if (!layer) return;
    auto& sections = layer->m_sections;
    const int left = std::max(0, layer->m_leftSectionIndex);
    const int right = std::min(
        layer->m_rightSectionIndex,
        static_cast<int>(sections.size()) - 1
    );
    for (int i = left; i <= right; ++i) {
        auto* horizontal = sections[i];
        if (!horizontal) continue;
        const int bottom = std::max(0, layer->m_bottomSectionIndex);
        const int top = std::min(
            layer->m_topSectionIndex,
            static_cast<int>(horizontal->size()) - 1
        );
        for (int j = bottom; j <= top; ++j) {
            auto* section = horizontal->at(j);
            if (!section || static_cast<std::size_t>(i) >= layer->m_sectionSizes.size() ||
                !layer->m_sectionSizes[i] ||
                static_cast<std::size_t>(j) >= layer->m_sectionSizes[i]->size()) {
                continue;
            }
            const int count = std::min<int>(
                static_cast<int>(section->size()),
                layer->m_sectionSizes[i]->at(j)
            );
            for (int k = 0; k < count; ++k) {
                auto* object = section->at(k);
                if (object) callback(object);
            }
        }
    }
}
} // namespace

HitboxRenderer* HitboxRenderer::create(PlayLayer* layer) {
    if (!layer || !layer->m_objectLayer) return nullptr;

    auto* renderer = new HitboxRenderer();
    if (!renderer) return nullptr;

    renderer->m_parent = layer->m_objectLayer;
    renderer->m_node = CCDrawNode::create();
    if (!renderer->m_node) {
        delete renderer;
        return nullptr;
    }

    renderer->m_node->retain();
    renderer->m_node->setID("subbot-hitbox-overlay");
    renderer->m_node->setPosition({0.f, 0.f});
    renderer->m_node->setVisible(true);
    renderer->m_node->m_bUseArea = false;
    renderer->m_node->disableDrawArea();
    renderer->m_node->setBlendFunc(ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
    renderer->m_parent->addChild(renderer->m_node, 200000);
    return renderer;
}

HitboxRenderer::~HitboxRenderer() {
    if (m_node) {
        m_node->removeFromParentAndCleanup(true);
        CC_SAFE_RELEASE(m_node);
        m_node = nullptr;
    }
    m_parent = nullptr;
}

void HitboxRenderer::clearTrail() {
    for (auto& trail : m_trails) trail.clear();
}

void HitboxRenderer::drawPlayer(PlayerObject* player, ccColor4F color) {
    if (!m_node || !player) return;

    const float zoom = std::max(0.1f, PlayLayer::get()
        ? PlayLayer::get()->m_gameState.m_cameraZoom : 1.f);
    const float width = 0.85f / zoom;
    const auto rect = player->getObjectRect();
    const auto inner = player->getObjectRect(0.3f, 0.3f);

    if (auto* box = player->getOrientedBox()) {
        drawOriented(m_node, box->m_corners, withAlpha(color, 0.92f), width, 0.02f);
    }
    drawLineRect(m_node, rect, color, width);
    drawLineRect(m_node, inner, withAlpha(color, 0.68f), std::max(0.5f, width * 0.7f));

    const float radius = rect.size.width * 0.5f;
    if (radius > 0.f) {
        const auto segments = static_cast<unsigned int>(std::clamp(
            std::max(radius, 8.f) * 2.f * std::sqrt(zoom), 16.f, 96.f
        ));
        m_node->drawCircle(
            player->getPosition(),
            radius,
            ccc4f(0.f, 0.f, 0.f, 0.f),
            std::max(0.5f, width * 0.55f),
            withAlpha(color, 0.82f),
            segments
        );
    }
}

void HitboxRenderer::drawObjects(PlayLayer* layer) {
    if (!m_node || !layer || !subbot::state().hitboxesEnabled) return;
    const float zoom = std::max(0.1f, layer->m_gameState.m_cameraZoom);
    const float width = 0.62f / zoom;

    iterateVisibleObjects(layer, [&](GameObject* object) {
        if (!object || object->m_isGroupDisabled || !object->m_isActivated ||
            object->m_objectType == GameObjectType::Decoration) {
            return;
        }
        if (object == layer->m_player1 || object == layer->m_player2) return;
        const auto rect = object->getObjectRect();
        if (rect.size.width <= 0.f || rect.size.height <= 0.f) return;

        ccColor4F color = ccc4f(0.96f, 0.78f, 0.30f, 0.88f);
        switch (object->m_objectType) {
            case GameObjectType::Solid:
                color = object->m_isPassable
                    ? ccc4f(0.14f, 0.82f, 1.f, 0.90f)
                    : ccc4f(0.26f, 0.55f, 1.f, 0.96f);
                break;
            case GameObjectType::Slope:
                color = object->m_slopeIsHazard
                    ? ccc4f(1.f, 0.20f, 0.30f, 0.96f)
                    : ccc4f(0.32f, 0.62f, 1.f, 0.94f);
                break;
            case GameObjectType::Hazard:
            case GameObjectType::AnimatedHazard:
                color = ccc4f(1.f, 0.23f, 0.28f, 0.98f);
                break;
            default:
                // Interactable objects are shown in amber, matching the
                // source overlay's separate interactable category.
                break;
        }

        if ((object->m_objectType == GameObjectType::Hazard ||
             object->m_objectType == GameObjectType::AnimatedHazard) &&
            object->m_objectRadius > 0.f) {
            const float radius = object->m_objectRadius *
                std::max(object->m_scaleX, object->m_scaleY);
            const auto segments = static_cast<unsigned int>(std::clamp(
                std::max(radius, 8.f) * 2.f * std::sqrt(zoom), 16.f, 96.f
            ));
            m_node->drawCircle(
                object->getPosition(), radius,
                ccc4f(color.r, color.g, color.b, 0.025f),
                width, color, segments
            );
        } else if (auto* box = object->getOrientedBox();
                   box && object->m_objectType != GameObjectType::Solid) {
            drawOriented(m_node, box->m_corners, color, width, 0.015f);
        } else {
            drawLineRect(m_node, rect, color, width);
        }
    });
}

void HitboxRenderer::drawTrail() {
    if (!m_node || !subbot::state().hitboxTrailEnabled) return;

    for (std::size_t player = 0; player < m_trails.size(); ++player) {
        auto& trail = m_trails[player];
        const ccColor4F color = player == 0
            ? ccc4f(0.18f, 0.86f, 1.f, 0.56f)
            : ccc4f(1.f, 0.64f, 0.22f, 0.56f);
        std::size_t index = 0;
        for (auto const& unit : trail) {
            const float fade = 0.12f + 0.42f *
                (static_cast<float>(index + 1) /
                 static_cast<float>(std::max<std::size_t>(1, trail.size())));
            drawLineRect(m_node, unit.rect, withAlpha(color, fade), 0.55f);
            drawLineRect(m_node, unit.inner, withAlpha(color, fade * 0.65f), 0.45f);
            drawOriented(m_node, unit.rotated, withAlpha(color, fade), 0.45f);
            ++index;
        }
    }
}

void HitboxRenderer::update(PlayLayer* layer, float dt) {
    if (!m_node || !layer || !subbot::state().hitboxesEnabled) {
        if (m_node) m_node->clear();
        clearTrail();
        return;
    }

    m_node->clear();

    auto& settings = subbot::state();
    if (settings.hitboxTrailEnabled && dt > 0.f) {
        PlayerObject* players[] = {layer->m_player1, layer->m_player2};
        for (std::size_t i = 0; i < 2; ++i) {
            auto* player = players[i];
            if (!player) continue;
            auto* ob = player->getOrientedBox();
            m_trails[i].push_back({
                player->getObjectRect(),
                player->getObjectRect(0.3f, 0.3f),
                ob ? ob->m_corners : std::array<CCPoint, 4>{}
            });
            if (m_trails[i].size() > kMaxTrailSamples)
                m_trails[i].pop_front();
        }
    } else if (!settings.hitboxTrailEnabled) {
        clearTrail();
    }

    drawTrail();
    drawObjects(layer);

    drawPlayer(layer->m_player1, ccc4f(0.16f, 0.88f, 1.f, 0.98f));
    if (layer->m_gameState.m_isDualMode)
        drawPlayer(layer->m_player2, ccc4f(1.f, 0.62f, 0.22f, 0.98f));
}

} // namespace subbot::trajectory
