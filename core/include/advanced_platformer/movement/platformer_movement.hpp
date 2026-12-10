#pragma once

#include <optional>

#include <glm/vec2.hpp>

#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/physics/body.hpp"
#include "advanced_platformer/physics/collision.hpp"

namespace advanced_platformer
{
    class TileMap;

    enum class Facing
    {
        Left,
        Right
    };

    struct PlatformerMovementConfig
    {
        float maximumSpeed = 100.0F;
        float groundAcceleration = 800.0F;
        float airAcceleration = 400.0F;
        float groundDeceleration = 1000.0F;
        float jumpSpeed = 240.0F;
        float gravity = DefaultGravity;
        float jumpReleaseGravity = 2.0F * DefaultGravity;
        float maximumFallSpeed = DefaultMaximumFallSpeed;
        float coyoteDuration = 0.1F;
        float jumpBufferDuration = 0.1F;
        float mantleHeight = 0.0F;
        float mantleDuration = 0.15F;

        bool operator==(const PlatformerMovementConfig&) const = default;
    };

    void validatePlatformerMovementConfig(const PlatformerMovementConfig& config);

    Facing facingFor(const InputIntentions& intentions, Facing current);

    struct Mantle
    {
        glm::vec2 start{};
        glm::vec2 corner{};
        glm::vec2 end{};
        float elapsed = 0.0F;
    };

    struct PlatformerMovement
    {
        PlatformerMovementConfig config;
        bool grounded = false;
        float coyoteRemaining = 0.0F;
        float jumpBufferRemaining = 0.0F;
        bool blocked = false;
        std::optional<Mantle> mantle = std::nullopt;
    };

    CollisionContacts updatePlatformerMovement(
        const TileMap& map,
        Body& body,
        PlatformerMovement& movement,
        const InputIntentions& intentions,
        float deltaTime);
}
