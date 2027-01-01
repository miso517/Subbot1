#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>

#include "Path.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

namespace subbot::trajectory {

class Simulator final {
public:
    Simulator() = default;
    ~Simulator();

    Simulator(Simulator const&) = delete;
    Simulator& operator=(Simulator const&) = delete;

    bool init(PlayLayer* layer);
    void shutdown();
    void invalidate();
    void update(PlayLayer* layer);
    void resetAttempt(PlayLayer* layer);

    bool isFakePlayer(PlayerObject* player) const;
    bool isSimulating() const { return m_simulating; }
    bool isInitialized() const { return m_initialized; }
    bool hasDied(PlayerObject* player) const;
    void markDead(PlayerObject* player);
    PlayerObject* otherFake(PlayerObject* player) const;

    bool playerHasActivated(PlayerObject* player, EnhancedGameObject* object) const;
    bool realPlayerHasActivated(PlayerObject* player, EnhancedGameObject* object) const;
    void rememberActivated(EnhancedGameObject* object, PlayerObject* player);
    void clearActivated();

    std::vector<Path> const& paths() const { return m_paths; }
    PlayerObject* fakePlayer1() const { return m_fakePlayers[0]; }
    PlayerObject* fakePlayer2() const { return m_fakePlayers[1]; }

private:
    PlayerObject* createFakePlayer(PlayLayer* layer, int index);
    void copyPlayerState(PlayerObject* destination, PlayerObject* source);
    void simulatePath(
        PlayLayer* layer,
        PlayerObject* real,
        PlayerObject* fake,
        int playerIndex,
        int clickMode,
        int directionMode,
        Path& path
    );
    std::uint64_t stateSignature(PlayLayer* layer) const;

    PlayLayer* m_layer = nullptr;
    std::array<PlayerObject*, 2> m_fakePlayers{nullptr, nullptr};
    std::array<bool, 2> m_dead{false, false};
    std::array<std::unordered_set<std::uintptr_t>, 2> m_activated;
    std::vector<Path> m_paths;
    std::uint64_t m_lastSignature = 0;
    double m_lastComputeTime = 0.0;
    bool m_simulating = false;
    bool m_initialized = false;
};

Simulator& simulator();

namespace simphys {
void collisionCheckObjects(
    GJBaseGameLayer* layer,
    PlayerObject* player,
    std::vector<GameObject*>* objects,
    int objectCount,
    float dt
);
void teleportPlayer(
    GJBaseGameLayer* layer,
    TeleportPortalObject* portal,
    PlayerObject* player
);
void flipGravity(PlayerObject* player, bool upsideDown);
void propellPlayer(PlayerObject* player, float force, bool noEffects, int objectType);
void bumpPlayer(
    PlayerObject* player,
    float force,
    int objectType,
    bool playEffect,
    GameObject* object
);
void ringJump(PlayerObject* player, RingObject* ring);
void startDashing(PlayerObject* player, DashRingObject* ring);
void stopDashing(PlayerObject* player);
void checkSpawnObjects(GJBaseGameLayer* layer, PlayerObject* player);
void triggerObject(EffectGameObject* object, GJBaseGameLayer* layer, PlayerObject* player);
void activateForTrajectory(EffectGameObject* object, PlayerObject* player);
bool activatingPortal(GJBaseGameLayer* layer, PlayerObject* player, EffectGameObject* portal);
void togglePlayerScale(PlayerObject* player, bool smallSize);
} // namespace simphys

} // namespace subbot::trajectory
