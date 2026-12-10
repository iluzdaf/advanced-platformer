#include "advanced_platformer/movement/platformer_movement.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/coordinates.hpp"
#include "advanced_platformer/math/validation.hpp"
#include "advanced_platformer/physics/body.hpp"
#include "advanced_platformer/physics/collision.hpp"
#include "advanced_platformer/world/tile_map.hpp"

namespace advanced_platformer
{
    namespace
    {
        float moveTowards(float current, float target, float maximumChange)
        {
            if (current < target)
            {
                return std::min(current + maximumChange, target);
            }

            return std::max(current - maximumChange, target);
        }

        void validate(
            const PlatformerMovementConfig& config,
            const InputIntentions& intentions,
            float deltaTime)
        {
            requireSeconds(deltaTime, "Platformer movement time step");
            validatePlatformerMovementConfig(config);

            requireFinite(intentions.direction, "Input intentions");
        }

        void updateTimers(
            PlatformerMovement& movement,
            const InputIntentions& intentions,
            float deltaTime)
        {
            if (intentions.jumpPressed)
            {
                movement.jumpBufferRemaining = movement.config.jumpBufferDuration;
            }
            else
            {
                movement.jumpBufferRemaining =
                    std::max(0.0F, movement.jumpBufferRemaining - deltaTime);
            }

            if (movement.grounded)
            {
                movement.coyoteRemaining = movement.config.coyoteDuration;
            }
            else
            {
                movement.coyoteRemaining = std::max(0.0F, movement.coyoteRemaining - deltaTime);
            }
        }

        void updateHorizontalVelocity(
            Body& body,
            const PlatformerMovement& movement,
            const InputIntentions& intentions,
            float deltaTime)
        {
            const float direction = std::clamp(intentions.direction.x, -1.0F, 1.0F);
            if (direction == 0.0F && !movement.grounded)
            {
                return;
            }

            const float target = direction * movement.config.maximumSpeed;
            const float acceleration = direction == 0.0F   ? movement.config.groundDeceleration
                                       : movement.grounded ? movement.config.groundAcceleration
                                                           : movement.config.airAcceleration;
            body.velocity.x = moveTowards(body.velocity.x, target, acceleration * deltaTime);
        }

        void startBufferedJump(Body& body, PlatformerMovement& movement, bool jumpPressed)
        {
            const bool wantsToJump = jumpPressed || movement.jumpBufferRemaining > 0.0F;
            const bool canJump = movement.grounded || movement.coyoteRemaining > 0.0F;
            if (!wantsToJump || !canJump)
            {
                return;
            }

            body.velocity.y = -movement.config.jumpSpeed;
            movement.grounded = false;
            movement.coyoteRemaining = 0.0F;
            movement.jumpBufferRemaining = 0.0F;
        }

        bool wouldWalkOffLedge(const TileMap& map, const Body& body, float deltaTime)
        {
            if (body.velocity.x == 0.0F || deltaTime == 0.0F)
            {
                return false;
            }
            const int side = body.velocity.x < 0.0F ? -1 : 1;
            const float front = body.bounds.topLeft.x + (side > 0 ? body.bounds.size.x : 0.0F);
            const float probeX = front + static_cast<float>(side);
            const float belowFeet = feetOf(body.bounds).y + 1.0F;
            const Cell first = cellAt(map.tileSize(), {probeX, belowFeet});
            const int last =
                cellAt(map.tileSize(), {probeX + body.velocity.x * deltaTime, belowFeet}).x;
            for (int x = first.x; side > 0 ? x <= last : x >= last; x += side)
            {
                if (!map.blocksMovement({x, first.y}))
                {
                    return true;
                }
            }
            return false;
        }

        bool stopAtLedge(
            const TileMap& map,
            Body& body,
            const PlatformerMovement& movement,
            const InputIntentions& intentions,
            float deltaTime)
        {
            if (!intentions.avoidLedges || !movement.grounded ||
                !wouldWalkOffLedge(map, body, deltaTime))
            {
                return false;
            }

            body.velocity.x = 0.0F;
            return true;
        }

        void applyJumpAwareGravity(
            Body& body,
            const PlatformerMovement& movement,
            const InputIntentions& intentions,
            float deltaTime)
        {
            const bool cuttingJump = body.velocity.y < 0.0F && !intentions.jumpHeld;
            const float gravity =
                cuttingJump ? movement.config.jumpReleaseGravity : movement.config.gravity;
            applyGravity(body, gravity, movement.config.maximumFallSpeed, deltaTime);
        }
    }

    void validatePlatformerMovementConfig(const PlatformerMovementConfig& config)
    {
        const bool invalidConfig = !isFiniteNonNegative(config.maximumSpeed) ||
                                   !isFiniteNonNegative(config.groundAcceleration) ||
                                   !isFiniteNonNegative(config.airAcceleration) ||
                                   !isFiniteNonNegative(config.groundDeceleration) ||
                                   !isFiniteNonNegative(config.jumpSpeed) ||
                                   !isFiniteNonNegative(config.gravity) ||
                                   !isFiniteNonNegative(config.jumpReleaseGravity) ||
                                   !isFiniteNonNegative(config.maximumFallSpeed) ||
                                   !isFiniteNonNegative(config.coyoteDuration) ||
                                   !isFiniteNonNegative(config.jumpBufferDuration) ||
                                   !isFiniteNonNegative(config.ledgeHangDuration) ||
                                   !isFiniteNonNegative(config.ledgeClimbDuration);
        if (invalidConfig)
        {
            throw std::invalid_argument("Platformer movement configuration cannot be negative");
        }
    }

    Facing facingFor(const InputIntentions& intentions, Facing current)
    {
        const float decisive =
            intentions.aimDirection.x != 0.0F ? intentions.aimDirection.x : intentions.direction.x;
        if (decisive < 0.0F)
        {
            return Facing::Left;
        }
        return decisive > 0.0F ? Facing::Right : current;
    }

    namespace
    {
        bool fitsAt(const TileMap& map, const Aabb& bounds)
        {
            if (bounds.topLeft.x < 0.0F || rightOf(bounds) > map.pixelWidth() ||
                bounds.topLeft.y < 0.0F || bottomOf(bounds) > map.pixelHeight())
            {
                return false;
            }
            const CellRange cells = cellsCovered(map.tileSize(), bounds);
            for (int row = cells.first.y; row <= cells.last.y; ++row)
            {
                for (int column = cells.first.x; column <= cells.last.x; ++column)
                {
                    if (map.blocksMovement({column, row}))
                    {
                        return false;
                    }
                }
            }
            return true;
        }

        Aabb spanning(const Aabb& first, const Aabb& second)
        {
            const glm::vec2 topLeft = glm::min(first.topLeft, second.topLeft);
            const glm::vec2 bottomRight =
                glm::max(first.topLeft + first.size, second.topLeft + second.size);
            return {topLeft, bottomRight - topLeft};
        }

        int sideOf(float direction)
        {
            if (direction < 0.0F)
            {
                return -1;
            }
            return direction > 0.0F ? 1 : 0;
        }

        std::optional<float> ledgeTopPassed(
            const TileMap& map,
            const Aabb& bounds,
            float previousTop,
            int side)
        {
            const int tileSize = map.tileSize();
            const float probeX =
                side > 0 ? rightOf(bounds) + EdgeTolerance : bounds.topLeft.x - EdgeTolerance;
            const Cell ledge = cellAt(tileSize, {probeX, bounds.topLeft.y});
            const float top = static_cast<float>(ledge.y * tileSize);
            if (previousTop >= top || !map.blocksMovement(ledge) ||
                map.blocksMovement({ledge.x, ledge.y - 1}))
            {
                return std::nullopt;
            }
            return top;
        }

        void grabLedge(
            const TileMap& map,
            Body& body,
            PlatformerMovement& movement,
            const InputIntentions& intentions,
            const CollisionContacts& contacts,
            float previousTop)
        {
            const int side = sideOf(intentions.direction.x);
            const bool pressingIntoWall =
                (side < 0 && contacts.left) || (side > 0 && contacts.right);
            if (!movement.config.grabsLedges || movement.grounded || body.velocity.y < 0.0F ||
                intentions.direction.y > 0.0F || !pressingIntoWall)
            {
                return;
            }
            const std::optional<float> top = ledgeTopPassed(map, body.bounds, previousTop, side);
            if (!top.has_value())
            {
                return;
            }
            const glm::vec2 size = body.bounds.size;
            const Aabb hang{{body.bounds.topLeft.x, *top}, size};
            const Aabb corner{{hang.topLeft.x, *top - size.y}, size};
            const Aabb end{
                {hang.topLeft.x + static_cast<float>(side) * size.x, *top - size.y}, size};
            if (!fitsAt(map, hang) || !fitsAt(map, spanning(corner, hang)) ||
                !fitsAt(map, spanning(corner, end)))
            {
                return;
            }
            body.bounds.topLeft = hang.topLeft;
            body.velocity = {0.0F, 0.0F};
            movement.ledge = LedgeHold{side, hang.topLeft, corner.topLeft, end.topLeft};
        }

        CollisionContacts hangFromLedge(
            Body& body,
            PlatformerMovement& movement,
            LedgeHold& ledge,
            const InputIntentions& intentions,
            float deltaTime)
        {
            const int pressing = sideOf(intentions.direction.x);
            if (intentions.direction.y > 0.0F || pressing == -ledge.side)
            {
                movement.ledge.reset();
                return {};
            }
            ledge.hung += deltaTime;
            ledge.released = ledge.released || pressing != ledge.side;
            const bool heldLongEnough = ledge.hung >= movement.config.ledgeHangDuration;
            if (intentions.jumpPressed ||
                (pressing == ledge.side && (ledge.released || heldLongEnough)))
            {
                ledge.climbing = true;
                movement.jumpBufferRemaining = 0.0F;
            }
            body.velocity = {0.0F, 0.0F};
            return {.left = ledge.side < 0, .right = ledge.side > 0};
        }

        CollisionContacts climbOverLedge(
            Body& body,
            PlatformerMovement& movement,
            LedgeHold& ledge,
            float deltaTime)
        {
            ledge.elapsed += deltaTime;
            const float rise = glm::distance(ledge.hang, ledge.corner);
            const float across = glm::distance(ledge.corner, ledge.end);
            const float duration = movement.config.ledgeClimbDuration;
            const float progress =
                duration > 0.0F ? std::min(1.0F, ledge.elapsed / duration) : 1.0F;
            const float travelled = progress * (rise + across);
            const glm::vec2 position =
                travelled <= rise
                    ? ledge.hang + (ledge.corner - ledge.hang) * (travelled / rise)
                    : ledge.corner + (ledge.end - ledge.corner) * ((travelled - rise) / across);
            body.velocity = deltaTime > 0.0F ? (position - body.bounds.topLeft) / deltaTime
                                             : glm::vec2{0.0F, 0.0F};
            body.bounds.topLeft = position;
            if (progress < 1.0F)
            {
                return {};
            }
            movement.ledge.reset();
            movement.grounded = true;
            movement.coyoteRemaining = movement.config.coyoteDuration;
            body.velocity = {0.0F, 0.0F};
            return {.ground = true};
        }
    }

    CollisionContacts updatePlatformerMovement(
        const TileMap& map,
        Body& body,
        PlatformerMovement& movement,
        const InputIntentions& intentions,
        float deltaTime)
    {
        validate(movement.config, intentions, deltaTime);
        updateTimers(movement, intentions, deltaTime);
        if (movement.ledge.has_value())
        {
            movement.blocked = false;
            if (movement.ledge->climbing)
            {
                return climbOverLedge(body, movement, *movement.ledge, deltaTime);
            }
            const CollisionContacts holding =
                hangFromLedge(body, movement, *movement.ledge, intentions, deltaTime);
            if (movement.ledge.has_value())
            {
                return holding;
            }
        }
        updateHorizontalVelocity(body, movement, intentions, deltaTime);
        startBufferedJump(body, movement, intentions.jumpPressed);
        applyJumpAwareGravity(body, movement, intentions, deltaTime);

        const bool stoppedAtLedge = stopAtLedge(map, body, movement, intentions, deltaTime);

        const float previousTop = body.bounds.topLeft.y;
        const CollisionContacts contacts = moveBody(map, body, deltaTime);
        movement.blocked = stoppedAtLedge || contacts.left || contacts.right;
        movement.grounded = contacts.ground;
        grabLedge(map, body, movement, intentions, contacts, previousTop);
        return contacts;
    }
}
