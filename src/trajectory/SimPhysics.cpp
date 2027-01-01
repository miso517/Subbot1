#include "Simulator.hpp"

#include <Geode/Enums.hpp>
#include <Geode/Geode.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

using namespace geode::prelude;

namespace subbot::trajectory::simphys {

void activateForTrajectory(EffectGameObject* object, PlayerObject* player) {
    simulator().rememberActivated(object, player);
}

static void flipGravityInner(PlayerObject* player, bool upsideDown) {
    if (!player) return;
    player->m_isUpsideDown = upsideDown;
    player->m_lastFlipTime = player->m_totalTime;
    player->m_collidedBottomMaxY = 0.0;
    player->m_collidedTopMinY = 0.0;
    player->m_unkA29 = false;
    if (player->m_wasOnSlope || player->m_isOnSlope)
        player->m_slopeFlipGravityRelated = !player->m_slopeFlipGravityRelated;

    if (player->m_collisionLogTop) player->m_collisionLogTop->removeAllObjects();
    if (player->m_collisionLogBottom) player->m_collisionLogBottom->removeAllObjects();
    if (player->m_collisionLogLeft) player->m_collisionLogLeft->removeAllObjects();
    if (player->m_collisionLogRight) player->m_collisionLogRight->removeAllObjects();

    player->m_unk50C = -1;
    player->m_unk510 = -1;
    player->m_lastCollisionBottom = -1;
    player->m_lastCollisionTop = -1;
    player->m_lastCollisionLeft = -1;
    player->m_lastCollisionRight = -1;
    player->m_yVelocity *= 0.5;
    player->m_isOnGround = false;

    if (player->m_isBall) {
        player->m_isRotating = false;
        player->m_isBallRotating = false;
        player->m_isBallRotating2 = false;
        player->m_rotationSpeed = 0.0;
        player->runBallRotation2();
    }
}

void flipGravity(PlayerObject* player, bool upsideDown) {
    if (!player || player->m_isUpsideDown == upsideDown) return;
    auto* layer = GJBaseGameLayer::get();
    flipGravityInner(player, upsideDown);

    // In single-control dual mode the second simulated player mirrors gravity.
    if (!simulator().isFakePlayer(player) || !layer ||
        layer->m_gameState.m_unkBool31 || !layer->m_gameState.m_isDualMode ||
        (layer->m_levelSettings && layer->m_levelSettings->m_twoPlayerMode)) {
        return;
    }

    auto* other = simulator().otherFake(player);
    if (!other) return;
    if (player->m_isShip != other->m_isShip ||
        player->m_isBall != other->m_isBall ||
        player->m_isBird != other->m_isBird ||
        player->m_isSpider != other->m_isSpider ||
        player->m_isRobot != other->m_isRobot ||
        player->m_isSwing != other->m_isSwing) {
        return;
    }
    flipGravityInner(other, !upsideDown);
}

void propellPlayer(PlayerObject* player, float force, bool, int) {
    if (!player) return;
    player->m_maybeIsBoosted = true;
    player->m_isOnGround2 = false;
    player->m_isOnGround = false;
    player->m_isOnSlope = false;
    player->m_wasOnSlope = false;

    const float gravity = player->m_vehicleSize != 1.0 ? 0.8f : 1.0f;
    const float gravitySign = player->m_isUpsideDown ? -1.f : 1.f;
    const double velocity = force * gravity * gravitySign * 16.0;
    player->setYVelocity(velocity, 0);

    if (player->m_isBall || player->m_isSpider || player->m_isSwing)
        player->m_yVelocity *= 0.6;

    if (!player->m_isLocked && !player->m_isDashing) {
        player->m_isRotating = false;
        player->m_isBallRotating = false;
        player->m_isBallRotating2 = false;
        player->m_rotationSpeed = 0.0;
        if (!player->m_isBall) player->runBallRotation(velocity);
        else player->runNormalRotation(false, 1.0f);
    }
    player->m_lastGroundedPos = player->getPosition();
}

void bumpPlayer(
    PlayerObject* player, float force, int objectType, bool playEffect,
    GameObject* object
) {
    if (!player) return;
    if (player->m_isPlatformer || !player->m_fixRobotJump)
        player->m_touchedPad = true;

    if (objectType != 0x2c) {
        propellPlayer(player, force, playEffect, objectType);
        player->m_isAccelerating = false;
        if (objectType == 0x22) {
            player->m_isAccelerating = true;
            player->m_lastGroundedPos = CCPoint{0.f, 0.f};
        }
        return;
    }

    if (!object) {
        player->spiderTestJumpInternal(false);
        return;
    }
    const bool facingDown = player->m_isSideways
        ? object->isFacingLeft() : object->isFacingDown();
    if (player->m_isUpsideDown != facingDown)
        flipGravity(player, !player->m_isUpsideDown);
    player->spiderTestJumpInternal(false);
}

void startDashing(PlayerObject* player, DashRingObject* ring) {
    if (!player || !ring || player->m_isDashing) return;
    player->m_isDashing = true;
    player->m_lastLandTime = 0.0;
    player->m_isRotating = false;
    player->m_isBallRotating2 = false;
    player->m_isBallRotating = false;
    player->m_rotationSpeed = 0.0;
    player->m_dashRing = ring;
    player->m_dashStartTime = player->m_totalTime;

    float dashAngle = ring->getObjectRotation();
    if (ring->isFlipX()) dashAngle += 180.0f;
    if (std::fabs(ring->getRotationX() - ring->getRotationY()) > 179.0f)
        dashAngle += 180.0f;
    dashAngle = std::fmod(-dashAngle, 360.0f);
    if (dashAngle < -180.0f) dashAngle += 360.0f;
    else if (dashAngle > 180.0f) dashAngle -= 360.0f;

    float sidewaysAngle = 0.0f;
    if (player->m_isPlatformer) {
        sidewaysAngle = ring->m_dashSpeed * 5.77f;
    } else {
        if (player->m_isSideways) sidewaysAngle = -90.0f;
        if (player->m_isGoingLeft) sidewaysAngle += 180.0f;

        float angleHelper = dashAngle + sidewaysAngle;
        if (sidewaysAngle == 0.0f) angleHelper = dashAngle;
        if (angleHelper < -180.0f) angleHelper += 360.0f;
        else if (angleHelper > 180.0f) angleHelper -= 360.0f;
        if (std::fabs(angleHelper) > 90.0f) {
            dashAngle = angleHelper <= 0.0f ? -180.0f : 180.0f;
            angleHelper = dashAngle - angleHelper;
            if (angleHelper < -180.0f) angleHelper += 360.0f;
            else if (angleHelper > 180.0f) angleHelper -= 360.0f;
        }
        dashAngle = angleHelper;
        if (angleHelper > 70.0f || angleHelper < -70.0f) {
            dashAngle = 70.0f;
            if (angleHelper <= 0.0f) {
                if (angleHelper < 70.0f && angleHelper > -180.0f)
                    dashAngle = -70.0f;
            } else if (angleHelper <= 70.0f || angleHelper >= 180.0f) {
                dashAngle = -70.0f;
            }
        }
        if (sidewaysAngle != 0.0f) {
            dashAngle -= sidewaysAngle;
            if (dashAngle > 180.0f) {
                dashAngle -= 360.0f;
                sidewaysAngle = 1.0f;
            }
            if (dashAngle < -180.0f) dashAngle += 360.0f;
        }
        sidewaysAngle = 1.0f;
    }

    const float radians = dashAngle * 0.017453292519943295f;
    CCPoint direction{std::cos(radians), std::sin(radians)};
    direction = direction * sidewaysAngle;
    if (player->m_isSideways) std::swap(direction.x, direction.y);

    double x = direction.x;
    player->m_dashX = x;
    player->m_dashY = direction.y;
    if (!player->m_isPlatformer) {
        x = direction.y / std::max(0.0001f, std::fabs(direction.x));
        player->m_dashY = x;
        player->m_dashX = std::fabs(x);
    } else if (x > 0.0) {
        player->doReversePlayer(false);
    } else if (x < 0.0) {
        player->doReversePlayer(true);
    }
    player->m_dashAngle = dashAngle;
    player->m_lastGroundedPos = CCPoint{0.f, 0.f};
}

void stopDashing(PlayerObject* player) {
    if (!player || !player->m_isDashing) return;
    player->m_isDashing = false;
    player->m_lastLandTime = 0.0;

    if (player->m_isPlatformer && player->m_dashRing) {
        const CCPoint boosted{
            static_cast<float>(player->m_dashX) * player->m_dashRing->m_endBoost,
            static_cast<float>(player->m_dashY) * player->m_dashRing->m_endBoost
        };
        player->m_isAccelerating = true;
        player->m_yVelocity = boosted.y;
        player->m_platformerXVelocity = boosted.x;
        player->m_affectedByForces = true;
        if (player->m_dashRing->m_stopSlide) {
            player->m_isAccelerating = false;
            player->m_affectedByForces = false;
        }
    }
    player->m_dashRing = nullptr;

    if (player->m_isPlatformer) {
        float magnitude = std::sqrt(
            static_cast<float>(player->m_dashX * player->m_dashX +
                               player->m_dashY * player->m_dashY)
        );
        magnitude = magnitude <= 17.3f
            ? (magnitude / 17.3f) * 1.5f + 0.5f : 2.0f;
        const float sizeFactor = player->m_vehicleSize == 1.0 ? 0.433333f : 0.333333f;
        const float sideways = player->m_isSideways ? -1.f : 1.f;
        const float gravity = player->m_isUpsideDown ? -180.f : 180.f;
        const float left = player->m_isGoingLeft ? -1.f : 1.f;
        player->m_rotationSpeed = gravity * left * sideways *
            static_cast<float>(player->m_gravityMod) * magnitude / sizeFactor;
        player->m_isRotating = true;
    }

    if (player->m_isBall && player->m_isPlatformer) {
        player->m_isRotating = false;
        player->m_isBallRotating = false;
        player->m_rotationSpeed = 0.0;
    }
    if (player->m_isBall) player->runBallRotation(1.0f);
}

void togglePlayerScale(PlayerObject* player, bool smallSize) {
    if (!player) return;
    if (player->m_vehicleSize == 1.0f && !smallSize) return;
    if (smallSize) {
        if (player->m_vehicleSize != 1.0f) return;
        player->m_vehicleSize = 0.6f;
    } else {
        if (player->m_isPlatformer) player->m_stateScale = 2;
        player->m_vehicleSize = 1.0f;
    }
    player->m_spriteWidthScale = player->m_vehicleSize;
    player->m_spriteHeightScale = player->m_vehicleSize;
    player->setScaleX(player->m_vehicleSize);
    player->setScaleY(player->m_vehicleSize);
}

void ringJump(PlayerObject* player, RingObject* ring) {
    if (!player || !ring || player->m_isDead ||
        player->m_usedRings.contains(ring->m_uniqueID) ||
        !player->m_stateRingJump || player->m_isDashing ||
        !player->m_stateJumpBuffered) return;

    const auto type = ring->m_objectType;
    const bool customOrTeleport =
        type == GameObjectType::CustomRing ||
        type == GameObjectType::TeleportOrb;
    if ((player->m_touchedRing || customOrTeleport) &&
        (player->m_touchedCustomRing || type != GameObjectType::CustomRing)) {
        if (player->m_touchedGravityPortal && type != GameObjectType::TeleportOrb)
            return;
        if (type != GameObjectType::TeleportOrb) return;
    }

    if (ring->m_isReverse) player->reversePlayer(ring);
    player->m_ringJumpRelated = true;
    player->m_usedRings.insert(ring->m_uniqueID);
    if (type == GameObjectType::CustomRing) player->m_touchedCustomRing = true;
    else if (type == GameObjectType::TeleportOrb) player->m_touchedGravityPortal = true;
    else player->m_touchedRing = true;

    if (player->m_touchingRings) player->m_touchingRings->removeObject(ring, true);
    if (!customOrTeleport) player->m_padRingRelated = true;

    if (type == GameObjectType::CustomRing) return;
    if (type == GameObjectType::TeleportOrb) {
        teleportPlayer(player->m_gameLayer, static_cast<TeleportPortalObject*>(ring), player);
        return;
    }

    if (type == GameObjectType::SpiderOrb) {
        const bool facingDown = player->m_isSideways ? ring->isFacingLeft() : ring->isFacingDown();
        if (facingDown != player->m_isUpsideDown)
            flipGravity(player, !player->m_isUpsideDown);
        player->spiderTestJumpInternal(false);
    }

    if (type == GameObjectType::DashRing) {
        startDashing(player, static_cast<DashRingObject*>(ring));
        return;
    }
    if (type == GameObjectType::GravityDashRing) {
        flipGravity(player, !player->m_isUpsideDown);
        startDashing(player, static_cast<DashRingObject*>(ring));
        return;
    }

    player->m_stateRingJump = false;
    if (type == GameObjectType::DropRing) {
        float gravity = player->m_isUpsideDown ? -1.0f : 1.0f;
        float velocity = gravity * -15.0f;
        if (player->m_isShip || player->m_isBird || player->m_isDart || player->m_isSwing) {
            velocity = gravity * -14.0f;
            if (player->m_isBird) velocity *= 0.8f;
        } else if (!player->m_isRobot && player->m_isSpider) {
            velocity *= 1.1f;
        }
        player->setYVelocity(velocity, 1);
        if (!player->m_isBall && !player->m_isLocked && !player->m_isDashing) {
            player->m_isRotating = false;
            player->m_isBallRotating2 = false;
            player->m_isBallRotating = false;
            player->m_rotationSpeed = 0.0;
            player->runNormalRotation(false, 1.0f);
        } else {
            player->runBallRotation2();
        }
        player->m_hasEverHitRing = true;
        player->m_isAccelerating = true;
        if (player->m_isBall || player->m_isSwing) player->m_jumpBuffered = false;
        return;
    }

    player->m_maybeIsBoosted = true;
    player->m_isOnGround2 = false;
    player->m_isOnGround = false;
    float gravity = player->m_vehicleSize != 1.0f ? 0.8f : 1.0f;
    float yStart = static_cast<float>(player->m_yStart);
    if (type == GameObjectType::GravityRing) yStart *= 0.8f;
    else if (type == GameObjectType::GreenRing) {
        if (player->m_isShip) yStart *= 0.7f;
    } else if (type == GameObjectType::PinkJumpRing) {
        if (player->m_isShip) yStart *= 0.37f;
        else if (player->m_isBird) yStart *= 0.42f;
        else if (player->m_isBall) yStart *= 0.77f;
        else yStart *= 0.72f;
    } else if (type == GameObjectType::RedJumpRing) {
        player->m_isAccelerating = true;
        if (!player->m_isShip) {
            if (player->m_isBird) yStart *= player->m_vehicleSize == 1.0f ? 1.02f : 1.36f;
            else if (player->m_isBall) { /* vanilla red-orb multiplier is 1.0 */ }
            else if (player->m_isRobot) yStart *= 1.28f;
            else if (player->m_isSpider) yStart *= 1.34f;
            else yStart *= 1.38f;
        } else if (player->m_vehicleSize != 1.0f) {
            yStart *= 1.4f;
        }
    } else if (player->m_isRobot) {
        yStart *= 0.9f;
    }

    if (type == GameObjectType::GreenRing)
        flipGravity(player, !player->m_isUpsideDown);

    const float gravitySign = player->m_isUpsideDown ? -1.f : 1.f;
    player->setYVelocity(gravitySign * yStart * gravity, static_cast<int>(gravitySign));
    if (!player->m_isBall && !player->m_isLocked && !player->m_isDashing) {
        player->m_isRotating = false;
        player->m_isBallRotating2 = false;
        player->m_isBallRotating = false;
        player->m_rotationSpeed = 0.0;
        player->runNormalRotation(false, 1.0f);
    } else {
        player->runBallRotation2();
    }
    player->m_lastGroundedPos = player->getPosition();
    player->m_hasEverHitRing = true;
    if (player->m_isSwing) player->m_yVelocity *= 0.6;
    else if (player->m_isBall || player->m_isSpider) player->m_yVelocity *= 0.7;

    if (type == GameObjectType::GravityRing)
        flipGravity(player, !player->m_isUpsideDown);
    if (type == GameObjectType::RedJumpRing)
        player->m_isAccelerating = true;
}

static void redirectPlayerForce(
    PlayerObject* player, float force, float, float, float
) {
    CCPoint velocity{
        static_cast<float>(player->m_platformerXVelocity),
        static_cast<float>(player->m_yVelocity)
    };
    const float angle = force * 0.017453292f -
        std::atan2(velocity.y, velocity.x);
    const float sine = std::sin(angle);
    const float cosine = std::cos(angle);
    CCPoint rotated{
        velocity.x * sine - velocity.y * cosine,
        velocity.x * cosine + velocity.y * sine
    };
    if (player->m_isSideways) std::swap(rotated.x, rotated.y);
    player->m_yVelocity = rotated.y;
    player->m_isAccelerating = true;
    if (player->m_isPlatformer) {
        player->m_platformerXVelocity = rotated.x;
        player->m_affectedByForces = true;
    }
}

void teleportPlayer(
    GJBaseGameLayer* layer, TeleportPortalObject* portal, PlayerObject* player
) {
    if (!layer || !portal) return;
    if (!player) player = layer->m_player1;
    if (!player) return;

    player->m_wasTeleported = true;
    if (portal->m_orangePortal) {
        const CCPoint blueStart = portal->getStartPos();
        const CCPoint orangeStart = portal->m_orangePortal->getStartPos();
        portal->m_teleportYOffset = orangeStart.y - blueStart.y;
    }

    const CCPoint playerPosition = player->getPosition();
    TeleportPortalObject* destination = portal->m_orangePortal;
    if (!destination && portal->m_targetGroupID > 0) {
        const int groupID = std::clamp(portal->m_targetGroupID, 0, 9999);
        if (static_cast<std::size_t>(groupID) < layer->m_groups.size()) {
            auto* group = layer->m_groups[groupID];
            if (!group) {
                group = CCArray::create();
                layer->m_groupDict->setObject(group, groupID);
                layer->m_groups[groupID] = group;
            }
            const unsigned int count = group->count();
            if (count > 0) {
                unsigned int index = 0;
                if (count > 1) index = static_cast<unsigned int>(
                    (static_cast<double>(std::rand()) / RAND_MAX) * count
                ) % count;
                destination = typeinfo_cast<TeleportPortalObject*>(group->objectAtIndex(index));
            }
        }
    }

    if (destination) {
        CCPoint destinationPosition{};
        CCPoint portalPosition = portal->getPosition();
        player->m_lastPortalPos = portal->getPosition();
        player->m_lastActivatedPortal = portal;
        player->m_fallStartY = 0.0f;

        if (portal->m_objectID == 0x2eb) {
            portalPosition = portal->getRealPosition();
            destinationPosition = CCPoint{
                playerPosition.x,
                portalPosition.y + portal->m_teleportYOffset
            };
        } else {
            destinationPosition = destination->getPosition();
        }

        if (portal->m_saveOffset) {
            portalPosition = portal->getRealPosition();
            portalPosition -= playerPosition;
            destinationPosition -= portalPosition;
        }
        if (portal->m_ignoreX) destinationPosition.x = playerPosition.x;
        if (portal->m_ignoreY) destinationPosition.y = playerPosition.y;
        player->setPosition(destinationPosition);
    }

    if (portal->m_gravityMode > 0) {
        bool gravity = false;
        if (portal->m_gravityMode == 2) gravity = true;
        else if (portal->m_gravityMode == 3) gravity = !player->m_isUpsideDown;
        flipGravity(player, gravity);
    }

    float forceRelated = 0.0f;
    if (destination) {
        const float gravityForceMod =
            (portal->m_objectID == 0x26 || portal->m_objectID == 0x2eb ||
             portal->m_objectID == 0x2ed || portal->m_objectID == 0x810 ||
             portal->m_objectID == 0xb56) ? 180.0f : 90.0f;
        const float flipMod = portal->isFlipX() ? 180.0f : 1.0f;
        forceRelated = flipMod - destination->getRotationX() + gravityForceMod;
    } else {
        const float flipMod = portal->isFlipX() ? 180.0f : 1.0f;
        forceRelated = flipMod - portal->getRotationX();
    }

    if (portal->m_redirectForceEnabled) {
        redirectPlayerForce(
            player, forceRelated, portal->m_redirectForceMod,
            portal->m_redirectForceMin, portal->m_redirectForceMax
        );
    } else if (portal->m_staticForceEnabled) {
        const float force = portal->m_staticForce;
        if (force == 0.0f && !portal->m_staticForceAdditive) {
            player->m_isAccelerating = false;
            player->m_yVelocity = 0.0;
            if (player->m_isPlatformer) {
                player->m_platformerXVelocity = 0.0;
                player->m_affectedByForces = false;
            }
        } else {
            const float radians = forceRelated * 0.017453292f;
            CCPoint direction{std::cos(radians), std::sin(radians)};
            const float magnitude = direction.getLength();
            if (magnitude > 0.0f) {
                CCPoint vector = direction * (force / magnitude);
                if (player->m_isSideways) std::swap(vector.x, vector.y);
                player->m_isAccelerating = true;
                double y = vector.y;
                if (portal->m_staticForceAdditive) y += player->m_yVelocity;
                player->m_yVelocity = y;
                if (player->m_isPlatformer) {
                    double x = vector.x;
                    if (portal->m_staticForceAdditive) x += player->m_platformerXVelocity;
                    player->m_platformerXVelocity = x;
                    player->m_affectedByForces = true;
                }
            }
        }
    }

    if (portal->m_snapGround)
        player->m_lastGroundedPos = player->getPosition();
}

bool activatingPortal(
    GJBaseGameLayer* layer, PlayerObject* player, EffectGameObject* portal
) {
    if (!layer || !player || !portal ||
        !layer->canBeActivatedByPlayer(player, portal)) return false;
    if (simulator().playerHasActivated(player, portal)) return false;

    layer->playerWillSwitchMode(player, portal);
    const auto type = portal->m_objectType;
    const bool same =
        (type == GameObjectType::ShipPortal && player->m_isShip) ||
        (type == GameObjectType::BallPortal && player->m_isBall) ||
        (type == GameObjectType::UfoPortal && player->m_isBird) ||
        (type == GameObjectType::WavePortal && player->m_isDart) ||
        (type == GameObjectType::SpiderPortal && player->m_isSpider) ||
        (type == GameObjectType::SwingPortal && player->m_isSwing) ||
        (type == GameObjectType::RobotPortal && player->m_isRobot) ||
        (type == GameObjectType::CubePortal &&
            !(player->m_isShip || player->m_isBall || player->m_isBird ||
              player->m_isDart || player->m_isSpider || player->m_isSwing));

    const CCPoint position = player->getPosition();
    player->switchedToMode(type);
    switch (type) {
        case GameObjectType::ShipPortal: player->toggleFlyMode(true, true); break;
        case GameObjectType::BallPortal: player->toggleRollMode(true, true); break;
        case GameObjectType::UfoPortal: player->toggleBirdMode(true, true); break;
        case GameObjectType::WavePortal: player->toggleDartMode(true, true); break;
        case GameObjectType::SpiderPortal: player->toggleSpiderMode(true, true); break;
        case GameObjectType::SwingPortal: player->toggleSwingMode(true, true); break;
        case GameObjectType::RobotPortal: player->toggleRobotMode(true, true); break;
        default: break;
    }
    player->setPosition(position);
    if (player->m_iconSprite) player->m_iconSprite->setPosition(position);
    if (player->m_vehicleSprite) player->m_vehicleSprite->setPosition(position);
    player->m_lastPortalPos = portal->getPosition();
    player->m_lastActivatedPortal = portal;
    activateForTrajectory(portal, player);
    return !same;
}

void triggerObject(
    EffectGameObject* object, GJBaseGameLayer* layer, PlayerObject* player
) {
    if (!object || !layer || !player) return;
    switch (object->m_objectID) {
        case 200: *reinterpret_cast<float*>(&layer->m_gameState.m_timeModRelated) = 0.7f; break;
        case 201: *reinterpret_cast<float*>(&layer->m_gameState.m_timeModRelated) = 0.9f; break;
        case 202: *reinterpret_cast<float*>(&layer->m_gameState.m_timeModRelated) = 1.1f; break;
        case 203: *reinterpret_cast<float*>(&layer->m_gameState.m_timeModRelated) = 1.3f; break;
        case 1334: *reinterpret_cast<float*>(&layer->m_gameState.m_timeModRelated) = 1.6f; break;
        case 2066: {
            if (object->m_followCPP) break;
            const bool isP2 = player == simulator().fakePlayer2();
            if (!object->m_targetPlayer2 && !isP2) player->m_gravityMod = object->m_gravityValue;
            if (object->m_targetPlayer2 && isP2) player->m_gravityMod = object->m_gravityValue;
            break;
        }
        case 2900: {
            auto* rotate = static_cast<RotateGameplayGameObject*>(object);
            if (rotate->m_changeChannel) {
                layer->m_gameState.m_currentChannel = rotate->m_targetChannelID;
                layer->m_gameState.m_spawnChannelRelated1[rotate->m_targetChannelID] =
                    rotate->m_groundDirection == 2 || rotate->m_groundDirection == 3;
            }
            if (rotate->m_channelOnly) break;
            auto apply = [rotate](PlayerObject* target) {
                target->rotateGameplay(
                    rotate->m_moveDirection, rotate->m_groundDirection,
                    rotate->m_editVelocity, rotate->m_velocityModX,
                    rotate->m_velocityModY, rotate->m_overrideVelocity,
                    rotate->m_dontSlide
                );
            };
            apply(player);
            if (layer->m_gameState.m_isDualMode && simulator().isFakePlayer(player)) {
                auto* other = simulator().otherFake(player);
                if (other && !simulator().playerHasActivated(other, object) &&
                    !simulator().realPlayerHasActivated(other, object)) {
                    apply(other);
                    activateForTrajectory(object, other);
                }
            }
            break;
        }
        case 3022:
            teleportPlayer(layer, static_cast<TeleportPortalObject*>(object), player);
            break;
        default:
            break;
    }
    activateForTrajectory(object, player);
}

void checkSpawnObjects(GJBaseGameLayer* layer, PlayerObject* player) {
    if (!layer || !player || !layer->m_spawnObjects) return;
    auto* objects = static_cast<CCArray*>(
        layer->m_spawnObjects->objectForKey(layer->m_gameState.m_currentChannel)
    );
    if (!objects) return;

    const int channel = layer->m_gameState.m_currentChannel;
    const auto& forward = layer->m_gameState.m_spawnChannelRelated0;
    const auto& backward = layer->m_gameState.m_spawnChannelRelated1;
    auto startIt = forward.find(channel);
    auto backIt = backward.find(channel);
    const int start = startIt == forward.end() ? 0 : startIt->second;
    const bool goingBack = backIt != backward.end() && backIt->second;
    const CCPoint position = player->getPosition();

    for (int i = start; static_cast<unsigned int>(i) < objects->count(); ++i) {
        auto* object = static_cast<SpawnTriggerGameObject*>(objects->objectAtIndex(i));
        if (!object || (object->m_objectID != 2066 && object->m_objectID != 2900 &&
            object->m_objectID != 3022 && object->m_objectID != 901)) continue;

        const CCPoint objectPosition = object->m_speedStart;
        if (player->m_isSideways) {
            if (goingBack ? objectPosition.y < position.y : objectPosition.y > position.y)
                break;
        } else {
            if (goingBack ? objectPosition.x < position.x : objectPosition.x > position.x)
                break;
        }
        if (object->m_isGroupDisabled) continue;
        if (simulator().playerHasActivated(player, object) ||
            simulator().realPlayerHasActivated(player, object)) continue;
        if (!object->m_isTouchTriggered)
            triggerObject(object, layer, player);
    }
}

void collisionCheckObjects(
    GJBaseGameLayer* layer, PlayerObject* player,
    std::vector<GameObject*>* objects, int objectCount, float dt
) {
    if (!layer || !player || !objects || objectCount <= 0) return;
    const CCRect playerRect = player->getObjectRect();

    for (int i = 0; i < objectCount; ++i) {
        GameObject* object = objects->at(static_cast<std::size_t>(i));
        if (!object) continue;

        const auto type = object->m_objectType;
        if (type == GameObjectType::Decoration ||
            type == GameObjectType::CollisionObject ||
            type == GameObjectType::SecretCoin ||
            type == GameObjectType::UserCoin ||
            type == GameObjectType::Collectible ||
            type == GameObjectType::EnterEffectObject ||
            object->m_objectID == 286 || object->m_objectID == 287 ||
            object->m_isGroupDisabled || object->m_isDisabled) continue;

        if (type == GameObjectType::Solid || type == GameObjectType::Breakable) {
            if (layer->m_solidCollisionObjectsCount < layer->m_solidCollisionObjectsIndex) {
                layer->m_solidCollisionObjects.at(layer->m_solidCollisionObjectsCount++) = object;
            } else {
                layer->m_solidCollisionObjects.push_back(object);
                ++layer->m_solidCollisionObjectsCount;
                ++layer->m_solidCollisionObjectsIndex;
            }
            continue;
        }
        if (object == layer->m_anticheatSpike) continue;
        if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
            if (layer->m_hazardCollisionObjectsCount < layer->m_hazardCollisionObjectsIndex) {
                layer->m_hazardCollisionObjects.at(layer->m_hazardCollisionObjectsCount++) = object;
            } else {
                layer->m_hazardCollisionObjects.push_back(object);
                ++layer->m_hazardCollisionObjectsCount;
                ++layer->m_hazardCollisionObjectsIndex;
            }
            continue;
        }

        auto* effect = typeinfo_cast<EffectGameObject*>(object);
        if (!effect) continue;
        if ((simulator().playerHasActivated(player, effect) ||
             simulator().realPlayerHasActivated(player, effect)) &&
            type != GameObjectType::Slope) continue;

        CCRect rect = type == GameObjectType::Slope
            ? object->getObjectRect(2.0f, 2.0f)
            : object->getObjectRect();
        if (object->m_objectRadius <= 0.0f) {
            if (!playerRect.intersectsRect(rect)) continue;
        } else if (!layer->playerCircleCollision(player, object)) {
            continue;
        }

        bool overlaps = true;
        if (object->m_shouldUseOuterOb &&
            (!layer->m_levelSettings->m_fixRadiusCollision || object->m_objectRadius <= 0.0f)) {
            OBB2D* box = object->getOrientedBox();
            player->updateOrientedBox();
            OBB2D* playerBox = static_cast<GameObject*>(player)->getOrientedBox();
            overlaps = box->overlaps1Way(playerBox);
        }
        if (type == GameObjectType::Slope) rect = object->getObjectRect();
        if (!overlaps) continue;

        switch (type) {
            case GameObjectType::InverseGravityPortal:
                player->m_lastPortalPos = object->getPosition();
                player->m_lastActivatedPortal = object;
                activateForTrajectory(effect, player);
                flipGravity(player, true);
                break;
            case GameObjectType::NormalGravityPortal:
                player->m_lastPortalPos = object->getPosition();
                player->m_lastActivatedPortal = object;
                activateForTrajectory(effect, player);
                flipGravity(player, false);
                break;
            case GameObjectType::GravityTogglePortal:
                player->m_lastPortalPos = object->getPosition();
                player->m_lastActivatedPortal = object;
                activateForTrajectory(effect, player);
                flipGravity(player, !player->m_isUpsideDown);
                break;
            case GameObjectType::TeleportPortal:
                if (layer->canBeActivatedByPlayer(player, effect)) {
                    teleportPlayer(layer, static_cast<TeleportPortalObject*>(object), player);
                    activateForTrajectory(effect, player);
                }
                break;
            case GameObjectType::Slope:
                if (!player->m_isSideways) {
                    player->collidedWithSlopeInternal(dt, object, false);
                } else {
                    player->handleRotatedCollisionInternal(
                        dt, object, CCRect{0, 0, 0, 0}, false, false, true
                    );
                }
                break;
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
                if (player->m_touchingRings &&
                    !player->m_touchingRings->containsObject(object))
                    player->m_touchingRings->addObject(object);
                player->m_touchedRings.insert(object->m_uniqueID);
                if (!player->m_isShip && !player->m_isBird &&
                    !player->m_isDart && !player->m_isSwing &&
                    !static_cast<RingObject*>(object)->m_isSpawnOnly) {
                    ringJump(player, static_cast<RingObject*>(object));
                    activateForTrajectory(effect, player);
                }
                break;
            case GameObjectType::YellowJumpPad:
            case GameObjectType::PinkJumpPad:
            case GameObjectType::RedJumpPad:
            case GameObjectType::SpiderPad: {
                if (layer->canBeActivatedByPlayer(player, effect)) {
                    float force = 1.0f;
                    if (type == GameObjectType::PinkJumpPad) {
                        if (player->m_isShip) force = 0.35f;
                        else if (player->m_isBird) force = 0.4f;
                        else if (player->m_isBall || player->m_isSpider) force = 0.7f;
                        else force = 0.65f;
                    } else if (type == GameObjectType::RedJumpPad) {
                        if (player->m_isShip)
                            force = player->m_vehicleSize >= 1.0f ? 0.63f : 0.95f;
                        else if (player->m_isBird)
                            force = player->m_vehicleSize >= 1.0f ? 0.6f : 0.98f;
                        else force = 1.25f;
                    }
                    player->m_lastPortalPos = object->getPosition();
                    player->m_lastActivatedPortal = object;
                    activateForTrajectory(effect, player);
                    bumpPlayer(player, force, static_cast<int>(type), false, object);
                }
                break;
            }
            case GameObjectType::GravityPad: {
                const bool facingDown = player->m_isSideways
                    ? object->isFacingLeft() : object->isFacingDown();
                if (player->m_isUpsideDown == facingDown &&
                    layer->canBeActivatedByPlayer(player, effect)) {
                    if (effect->m_isReverse) player->reversePlayer(effect);
                    player->m_lastPortalPos = object->getPosition();
                    player->m_lastActivatedPortal = object;
                    activateForTrajectory(effect, player);
                    propellPlayer(player, 0.8f, false, 10);
                    flipGravity(player, !facingDown);
                    player->m_padRingRelated = true;
                }
                break;
            }
            case GameObjectType::MiniSizePortal:
                if (layer->canBeActivatedByPlayer(player, effect)) {
                    player->m_lastPortalPos = object->getPosition();
                    player->m_lastActivatedPortal = object;
                    activateForTrajectory(effect, player);
                    togglePlayerScale(player, true);
                }
                break;
            case GameObjectType::RegularSizePortal:
                if (layer->canBeActivatedByPlayer(player, effect)) {
                    player->m_lastPortalPos = object->getPosition();
                    player->m_lastActivatedPortal = object;
                    activateForTrajectory(effect, player);
                    togglePlayerScale(player, false);
                }
                break;
            case GameObjectType::Special:
                if (object->m_objectID == 0x743) player->m_stateHitHead = 2;
                else if (object->m_objectID == 0x6db) player->m_stateDartSlide = 2;
                else if (object->m_objectID == 0x715) player->m_stateNoAutoJump = 2;
                else if (object->m_objectID == 0x725 && player->m_isDashing) {
                    stopDashing(player);
                    player->m_jumpBuffered = false;
                } else if (object->m_objectID == 0xb32) player->m_stateFlipGravity = 2;
                else if (object->m_objectID == 2069 || object->m_objectID == 3645) {
                    player->m_stateForce = 2;
                    auto* block = static_cast<ForceBlockGameObject*>(object);
                    const int forceID = block->m_forceID;
                    if (forceID > 0) {
                        auto it = player->m_touchedForceIds.find(forceID);
                        if (it != player->m_touchedForceIds.end() && it->second) break;
                        player->m_touchedForceIds.insert({forceID, true});
                    }
                    player->m_stateForceVector += block->calculateForceToTarget(player);
                }
                break;
            case GameObjectType::CubePortal:
            case GameObjectType::ShipPortal:
            case GameObjectType::BallPortal:
            case GameObjectType::UfoPortal:
            case GameObjectType::WavePortal:
            case GameObjectType::SpiderPortal:
            case GameObjectType::SwingPortal:
            case GameObjectType::RobotPortal:
                activatingPortal(layer, player, effect);
                break;
            case GameObjectType::EnterEffectObject:
            case GameObjectType::Modifier:
                effect->activatedByPlayer(player);
                if (effect->m_isTouchTriggered)
                    triggerObject(effect, layer, player);
                break;
            default:
                break;
        }
    }
}

} // namespace subbot::trajectory::simphys
