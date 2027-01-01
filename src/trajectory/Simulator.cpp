#include "Simulator.hpp"

#include "../Runtime.hpp"
#include "Renderer.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>

using namespace geode::prelude;

namespace subbot::trajectory {

namespace {
constexpr int kClickHold = 0x1;
constexpr int kClickSwift = 0x2;
constexpr int kClickRelease = 0x4;
constexpr int kDirectionLeft = 0x8;
constexpr int kDirectionRight = 0x10;
constexpr double kBasePhysicsRate = 240.0;
constexpr double kComputeInterval = 0.04;

double monotonicSeconds() {
    using Clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

std::uint64_t hashCombine(std::uint64_t seed, std::uint64_t value) {
    seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    return seed;
}

std::uint64_t hashFloat(std::uint64_t seed, float value) {
    return hashCombine(seed, std::bit_cast<std::uint32_t>(value));
}

bool isClicking(PlayerObject* player) {
    if (!player) return false;
    auto it = player->m_holdingButtons.find(static_cast<int>(PlayerButton::Jump));
    return it != player->m_holdingButtons.end() && it->second;
}

DeathBox makeDeathBox(PlayerObject* player, float width) {
    DeathBox box{};
    if (!player) return box;
    auto inset = [width](CCRect rect) {
        rect.origin.x += width;
        rect.origin.y += width;
        rect.size.width = std::max(0.f, rect.size.width - width * 2.f);
        rect.size.height = std::max(0.f, rect.size.height - width * 2.f);
        return rect;
    };
    box.rect = inset(player->getObjectRect());
    box.inner = inset(player->getObjectRect(0.3f, 0.3f));
    box.rotation = player->getRotation();
    box.width = width;
    box.rotatedColor = ccc4f(0.02f, 0.035f, 0.05f, 0.98f);
    box.color = ccc4f(1.0f, 0.28f, 0.24f, 0.98f);
    box.innerColor = ccc4f(0.02f, 0.035f, 0.05f, 0.72f);
    return box;
}
} // namespace

Simulator::~Simulator() {
    shutdown();
}

Simulator& simulator() {
    static Simulator value;
    return value;
}

PlayerObject* Simulator::createFakePlayer(PlayLayer* layer, int index) {
    if (!layer || !layer->m_objectLayer) return nullptr;
    auto* player = PlayerObject::create(1, 1, layer, layer, true);
    if (!player) return nullptr;

    player->retain();
    player->setID(index == 0
        ? "subbot-trajectory-fake-p1"
        : "subbot-trajectory-fake-p2");
    player->setVisible(false);
    player->m_playEffects = false;
    player->setPosition({0.f, 105.f});
    layer->m_objectLayer->addChild(player, 100000 + index);
    return player;
}

bool Simulator::init(PlayLayer* layer) {
    if (!layer) return false;
    if (m_initialized && m_layer == layer && layer->m_objectLayer &&
        m_fakePlayers[0] && m_fakePlayers[1] &&
        m_fakePlayers[0]->getParent() == layer->m_objectLayer &&
        m_fakePlayers[1]->getParent() == layer->m_objectLayer) {
        return true;
    }

    shutdown();
    m_layer = layer;
    m_fakePlayers[0] = createFakePlayer(layer, 0);
    m_fakePlayers[1] = createFakePlayer(layer, 1);
    if (!m_fakePlayers[0] || !m_fakePlayers[1]) {
        shutdown();
        return false;
    }

    m_initialized = true;
    invalidate();
    log::info("Subbot trajectory: hidden simulation players created");
    return true;
}

void Simulator::shutdown() {
    for (auto*& player : m_fakePlayers) {
        if (player) {
            player->m_maybeLastGroundObject = nullptr;
            player->removeFromParentAndCleanup(true);
            player->release();
            player = nullptr;
        }
    }
    m_layer = nullptr;
    m_dead = {false, false};
    clearActivated();
    m_paths.clear();
    m_initialized = false;
    m_simulating = false;
    m_lastSignature = 0;
    m_lastComputeTime = 0.0;
}

void Simulator::invalidate() {
    m_lastSignature = 0;
    m_lastComputeTime = 0.0;
    m_paths.clear();
}

void Simulator::resetAttempt(PlayLayer* layer) {
    shutdown();
    if (layer) init(layer);
}

bool Simulator::isFakePlayer(PlayerObject* player) const {
    return player && (player == m_fakePlayers[0] || player == m_fakePlayers[1]);
}

bool Simulator::hasDied(PlayerObject* player) const {
    if (player == m_fakePlayers[0]) return m_dead[0];
    if (player == m_fakePlayers[1]) return m_dead[1];
    return false;
}

void Simulator::markDead(PlayerObject* player) {
    if (player == m_fakePlayers[0]) m_dead[0] = true;
    else if (player == m_fakePlayers[1]) m_dead[1] = true;
    if (isFakePlayer(player)) player->m_isDead = true;
}

PlayerObject* Simulator::otherFake(PlayerObject* player) const {
    if (player == m_fakePlayers[0]) return m_fakePlayers[1];
    if (player == m_fakePlayers[1]) return m_fakePlayers[0];
    return nullptr;
}

bool Simulator::playerHasActivated(
    PlayerObject* player, EnhancedGameObject* object
) const {
    if (!object || object->m_isMultiActivate) return false;
    if (player == m_fakePlayers[0])
        return m_activated[0].contains(reinterpret_cast<std::uintptr_t>(object));
    if (player == m_fakePlayers[1])
        return m_activated[1].contains(reinterpret_cast<std::uintptr_t>(object));
    return false;
}

bool Simulator::realPlayerHasActivated(
    PlayerObject* player, EnhancedGameObject* object
) const {
    if (!object || !m_layer) return false;
    PlayerObject* real = nullptr;
    if (player == m_fakePlayers[0]) real = m_layer->m_player1;
    else if (player == m_fakePlayers[1]) real = m_layer->m_player2;
    else return object->hasBeenActivatedByPlayer(player);
    return real && object->hasBeenActivatedByPlayer(real);
}

void Simulator::rememberActivated(
    EnhancedGameObject* object, PlayerObject* player
) {
    if (!object) return;
    const auto address = reinterpret_cast<std::uintptr_t>(object);
    if (player == m_fakePlayers[0]) m_activated[0].insert(address);
    else if (player == m_fakePlayers[1]) m_activated[1].insert(address);
}

void Simulator::clearActivated() {
    for (auto& activated : m_activated) activated.clear();
}

void Simulator::copyPlayerState(PlayerObject* destination, PlayerObject* source) {
    if (!destination || !source) return;

    destination->copyAttributes(source);
    auto* checkpoint = PlayerCheckpoint::create();
    if (checkpoint) {
        source->saveToCheckpoint(checkpoint);
        destination->loadFromCheckpoint(checkpoint);
    }

    destination->setPosition(source->getPosition());
    destination->setRotation(source->getRotation());
    destination->m_totalTime = source->m_totalTime;
    destination->m_playEffects = false;
    destination->m_isDead = false;
    destination->m_isOutOfBounds = false;
    destination->m_holdingButtons = source->m_holdingButtons;
    destination->m_maybeLastGroundObject = source->m_maybeLastGroundObject;
    destination->m_maybeReducedEffects = true;
    // Keep checkpoint-copied touching/used ring and slope-ground state.
    // Clearing these changes orb reuse and slope collision predictions.
    destination->setVisible(false);
}

std::uint64_t Simulator::stateSignature(PlayLayer* layer) const {
    if (!layer || !layer->m_player1) return 0;

    std::uint64_t hash = 0x535542424f545452ULL;
    auto addPlayer = [&](PlayerObject* player) {
        if (!player) {
            hash = hashCombine(hash, 0);
            return;
        }
        const auto position = player->getPosition();
        hash = hashFloat(hash, position.x);
        hash = hashFloat(hash, position.y);
        hash = hashFloat(hash, player->getRotation());
        hash = hashFloat(hash, static_cast<float>(player->m_yVelocity));
        hash = hashFloat(hash, static_cast<float>(player->m_platformerXVelocity));
        hash = hashFloat(hash, player->m_gravityMod);
        hash = hashFloat(hash, player->m_vehicleSize);
        hash = hashFloat(hash, player->m_playerSpeed);
        std::uint64_t flags = 0;
        flags |= static_cast<std::uint64_t>(player->m_isShip) << 0;
        flags |= static_cast<std::uint64_t>(player->m_isBird) << 1;
        flags |= static_cast<std::uint64_t>(player->m_isDart) << 2;
        flags |= static_cast<std::uint64_t>(player->m_isSwing) << 3;
        flags |= static_cast<std::uint64_t>(player->m_isBall) << 4;
        flags |= static_cast<std::uint64_t>(player->m_isSpider) << 5;
        flags |= static_cast<std::uint64_t>(player->m_isRobot) << 6;
        flags |= static_cast<std::uint64_t>(player->m_isUpsideDown) << 7;
        flags |= static_cast<std::uint64_t>(player->m_isDashing) << 8;
        flags |= static_cast<std::uint64_t>(player->m_holdingLeft) << 9;
        flags |= static_cast<std::uint64_t>(player->m_holdingRight) << 10;
        flags |= static_cast<std::uint64_t>(player->m_jumpBuffered) << 11;
        flags |= static_cast<std::uint64_t>(player->m_isPlatformer) << 12;
        flags |= static_cast<std::uint64_t>(player->m_isGoingLeft) << 13;
        hash = hashCombine(hash, flags);
        hash = hashCombine(hash, isClicking(player) ? 1 : 0);
    };

    addPlayer(layer->m_player1);
    addPlayer(layer->m_player2);
    hash = hashFloat(hash, layer->m_gameState.m_timeWarp);
    hash = hashFloat(hash, layer->m_gameState.m_cameraZoom);
    hash = hashCombine(hash, layer->m_gameState.m_isDualMode ? 1 : 0);
    hash = hashCombine(hash, layer->m_isPlatformer ? 1 : 0);
    hash = hashCombine(hash, subbot::state().timelineTick);
    hash = hashFloat(hash, static_cast<float>(subbot::state().trajectoryLength));
    hash = hashFloat(hash, static_cast<float>(subbot::state().trajectoryWidth));
    hash = hashCombine(hash, subbot::state().trajectoryTrailEnabled ? 1 : 0);
    return hash;
}

void Simulator::simulatePath(
    PlayLayer* layer,
    PlayerObject* real,
    PlayerObject* fake,
    int playerIndex,
    int clickMode,
    int directionMode,
    Path& path
) {
    if (!layer || !real || !fake) return;

    const GJGameState savedGameState = layer->m_gameState;
    copyPlayerState(fake, real);
    PlayerObject* otherReal = playerIndex == 0 ? layer->m_player2 : layer->m_player1;
    PlayerObject* otherFake = m_fakePlayers[playerIndex == 0 ? 1 : 0];

    const bool syncBoth = playerIndex == 0 &&
        layer->m_gameState.m_isDualMode && layer->m_levelSettings &&
        !layer->m_levelSettings->m_twoPlayerMode && otherReal && otherFake;
    if (syncBoth) copyPlayerState(otherFake, otherReal);

    m_dead = {false, false};
    clearActivated();

    const int mode = clickMode | directionMode;
    path.mode = mode;
    path.player2 = playerIndex == 1;
    path.width = std::max(
        0.75f,
        static_cast<float>(subbot::state().trajectoryWidth /
            std::max(0.1f, layer->m_gameState.m_cameraZoom))
    );

    Path secondaryPath{};
    if (syncBoth) {
        secondaryPath.mode = mode;
        secondaryPath.player2 = true;
        secondaryPath.width = path.width;
    }

    const bool isPlatformer = layer->m_levelSettings &&
        layer->m_levelSettings->m_platformerMode;
    const double requestedLength = std::clamp(
        subbot::state().trajectoryLength, 0.05, 5.0
    );
    const float initialTimeWarp = std::max(
        0.05f, static_cast<float>(layer->m_gameState.m_timeWarp)
    );
    const int initialIterations = static_cast<int>(std::clamp(
        std::ceil(requestedLength * kBasePhysicsRate / initialTimeWarp),
        1.0, 1200.0
    ));
    path.points.clear();
    path.points.reserve(static_cast<std::size_t>(initialIterations) + 1);
    path.points.push_back(fake->getPosition());

    const float baseWidth = path.width;
    path.color = clickMode == kClickHold
        ? ccc4f(1.0f, 0.68f, 0.18f, 0.96f)
        : clickMode == kClickSwift
            ? ccc4f(0.20f, 0.88f, 1.0f, 0.94f)
            : ccc4f(0.95f, 0.34f, 0.58f, 0.94f);
    if (playerIndex == 1) {
        path.color = ccc4f(
            1.0f - path.color.r * 0.35f,
            1.0f - path.color.g * 0.25f,
            1.0f,
            0.88f
        );
    }
    bool secondaryDied = false;
    if (syncBoth) {
        secondaryPath.color = ccc4f(
            1.0f - path.color.r,
            1.0f - path.color.g,
            1.0f - path.color.b,
            path.color.a
        );
    }

    secondaryPath.points.reserve(
        syncBoth ? static_cast<std::size_t>(initialIterations) + 1 : 0
    );
    if (syncBoth) secondaryPath.points.push_back(otherFake->getPosition());

    for (int step = 0; step < initialIterations; ++step) {
        if (hasDied(fake) || fake->m_isDead) break;

        const float timeWarp = std::clamp(
            static_cast<float>(layer->m_gameState.m_timeWarp),
            0.05f, 3.0f
        );
        const float physicsDt = timeWarp / static_cast<float>(kBasePhysicsRate);
        const float delta = physicsDt * 60.0f;

        // Preserve the 240 Hz game-state timeline used by Silicate's iterator.
        layer->m_gameState.m_totalTime += physicsDt;
        layer->m_gameState.m_bestTime += physicsDt / timeWarp;
        ++layer->m_gameState.m_currentProgress;
        layer->m_gameState.m_unkUint5 += static_cast<int>(std::round(timeWarp * 1000.0f));
        fake->m_totalTime += physicsDt;
        if (syncBoth) otherFake->m_totalTime += physicsDt;

        float timeMod = 0.0f;
        std::memcpy(&timeMod, &layer->m_gameState.m_timeModRelated, sizeof(float));
        if (timeMod != 0.0f) {
            layer->m_gameState.m_timeModRelated = 0;
            layer->m_gameState.m_timeModRelated2 = 0;
            fake->updateTimeMod(timeMod, true);
            if (syncBoth) otherFake->updateTimeMod(timeMod, true);
        }

        auto applyInput = [&](PlayerObject* player) {
            if (!player) return;
            if (clickMode == kClickHold) {
                player->pushButton(PlayerButton::Jump);
            } else if (clickMode == kClickSwift) {
                player->pushButton(PlayerButton::Jump);
                player->releaseButton(PlayerButton::Jump);
            } else {
                player->releaseButton(PlayerButton::Jump);
                player->m_jumpBuffered = false;
            }

            if (isPlatformer) {
                if (directionMode == kDirectionLeft) {
                    player->releaseButton(PlayerButton::Right);
                    player->pushButton(PlayerButton::Left);
                } else if (directionMode == kDirectionRight) {
                    player->releaseButton(PlayerButton::Left);
                    player->pushButton(PlayerButton::Right);
                } else {
                    player->releaseButton(PlayerButton::Left);
                    player->releaseButton(PlayerButton::Right);
                }
            }
        };
        applyInput(fake);
        if (syncBoth) applyInput(otherFake);

        fake->resetTouchedRings(false);
        fake->resetCollisionLog(false);
        fake->m_playEffects = false;
        fake->update(delta);
        fake->m_unkUnused3 = fake->getRotation();
        fake->updateRotation(delta);
        fake->m_shipRotation = fake->getPosition();

        if (syncBoth && !secondaryDied && !hasDied(otherFake) && !otherFake->m_isDead) {
            otherFake->resetTouchedRings(false);
            otherFake->resetCollisionLog(false);
            otherFake->m_playEffects = false;
            otherFake->update(delta);
            otherFake->m_unkUnused3 = otherFake->getRotation();
            otherFake->updateRotation(delta);
            otherFake->m_shipRotation = otherFake->getPosition();
        }

        const int collision = layer->checkCollisions(fake, delta, false);
        int otherCollision = 0;
        if (syncBoth && !secondaryDied && !hasDied(otherFake) && !otherFake->m_isDead)
            otherCollision = layer->checkCollisions(otherFake, delta, false);

        simphys::checkSpawnObjects(layer, fake);
        if (syncBoth && !secondaryDied && !hasDied(otherFake) && !otherFake->m_isDead)
            simphys::checkSpawnObjects(layer, otherFake);

        path.points.push_back(fake->getPosition());
        if (syncBoth && !secondaryDied)
            secondaryPath.points.push_back(otherFake->getPosition());
        if (collision == 1 || hasDied(fake) || fake->m_isDead) {
            path.death = makeDeathBox(fake, baseWidth * 0.65f);
            break;
        }
        if (syncBoth && !secondaryDied &&
            (otherCollision == 1 || hasDied(otherFake) || otherFake->m_isDead)) {
            secondaryPath.death = makeDeathBox(otherFake, baseWidth * 0.65f);
            secondaryDied = true;
        }
    }

    fake->setVisible(false);
    if (syncBoth) {
        otherFake->setVisible(false);
        if (secondaryPath.points.size() > 1)
            m_paths.push_back(std::move(secondaryPath));
    }
    clearActivated();
    layer->m_gameState = savedGameState;
}

void Simulator::update(PlayLayer* layer) {
    if (!layer || !subbot::state().trajectoryEnabled || !layer->m_player1) {
        m_paths.clear();
        return;
    }
    if (!layer->m_objectLayer) {
        shutdown();
        return;
    }
    const bool fakePlayersDetached =
        m_initialized && (
            !m_fakePlayers[0] || !m_fakePlayers[1] ||
            m_fakePlayers[0]->getParent() != layer->m_objectLayer ||
            m_fakePlayers[1]->getParent() != layer->m_objectLayer
        );
    if (!m_initialized || m_layer != layer || fakePlayersDetached) {
        if (!init(layer)) return;
    }

    const auto signature = stateSignature(layer);
    const auto now = monotonicSeconds();
    if (signature == m_lastSignature && now - m_lastComputeTime < kComputeInterval)
        return;
    if (now - m_lastComputeTime < kComputeInterval && m_lastSignature != 0)
        return;

    m_simulating = true;
    m_paths.clear();
    const int directions[] = {
        0,
        kDirectionLeft,
        kDirectionRight
    };
    const int clickModes[] = {
        kClickHold,
        kClickSwift,
        kClickRelease
    };
    const int directionCount = layer->m_levelSettings &&
        layer->m_levelSettings->m_platformerMode ? 3 : 1;

    const float zoom = std::max(0.1f, layer->m_gameState.m_cameraZoom);
    const float width = std::max(
        0.75f, static_cast<float>(subbot::state().trajectoryWidth / zoom)
    );
    const int playerCount = layer->m_player2 &&
        layer->m_gameState.m_isDualMode && layer->m_levelSettings &&
        layer->m_levelSettings->m_twoPlayerMode ? 2 : 1;

    for (int playerIndex = 0; playerIndex < playerCount; ++playerIndex) {
        auto* real = playerIndex == 0 ? layer->m_player1 : layer->m_player2;
        auto* fake = m_fakePlayers[playerIndex];
        if (!real || !fake) continue;

        for (int d = 0; d < directionCount; ++d) {
            for (const int click : clickModes) {
                Path path{};
                path.width = width;
                simulatePath(layer, real, fake, playerIndex, click, directions[d], path);
                if (path.points.size() > 1) m_paths.push_back(std::move(path));
            }
        }
    }

    m_simulating = false;
    m_lastSignature = stateSignature(layer);
    m_lastComputeTime = now;
}

} // namespace subbot::trajectory
