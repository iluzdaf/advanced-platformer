#include "advanced_platformer/navigation/path_follower.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <utility>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "advanced_platformer/input/input_program.hpp"
#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/validation.hpp"
#include "advanced_platformer/movement/flying_movement.hpp"
#include "advanced_platformer/movement/platformer_movement.hpp"
#include "advanced_platformer/movement/surface_climb.hpp"
#include "advanced_platformer/navigation/navigation_path.hpp"
#include "advanced_platformer/navigation/traversal.hpp"
#include "advanced_platformer/physics/body.hpp"

namespace advanced_platformer
{
    namespace
    {
        constexpr float ArrivalDistance = 1.0F;
        constexpr float FlyingArrivalDistance = 0.001F;
        constexpr float StoppedSpeed = 0.001F;

        float directionTowards(float from, float to)
        {
            if (to < from)
            {
                return -1.0F;
            }
            return to > from ? 1.0F : 0.0F;
        }

        bool arrivedAt(glm::vec2 feet, glm::vec2 point)
        {
            return std::abs(point.x - feet.x) <= ArrivalDistance &&
                   std::abs(point.y - feet.y) <= ArrivalDistance;
        }

        bool stoppedAt(const Body& body, const PlatformerMovement& movement, glm::vec2 point)
        {
            return movement.grounded && arrivedAt(feetOf(body.bounds), point) &&
                   std::abs(body.velocity.x) <= StoppedSpeed;
        }

        bool standsOffHeight(const Body& body, const PlatformerMovement& movement, glm::vec2 point)
        {
            return movement.grounded && std::abs(point.y - feetOf(body.bounds).y) > ArrivalDistance;
        }

        InputIntentions approachAndBrake(
            const Body& body,
            const PlatformerMovement& movement,
            glm::vec2 takeoff)
        {
            InputIntentions intentions;
            if (!movement.grounded)
            {
                return intentions;
            }

            const glm::vec2 feet = feetOf(body.bounds);
            const float horizontalOffset = takeoff.x - feet.x;
            const float verticalOffset = takeoff.y - feet.y;
            if (std::abs(verticalOffset) > ArrivalDistance ||
                std::abs(horizontalOffset) <= ArrivalDistance)
            {
                return intentions;
            }

            const float direction = directionTowards(feet.x, takeoff.x);
            const float speedTowardTarget = body.velocity.x * direction;
            const float deceleration = movement.config.groundDeceleration;
            const float brakingDistance =
                deceleration > 0.0F && speedTowardTarget > 0.0F
                    ? speedTowardTarget * speedTowardTarget / (2.0F * deceleration)
                    : 0.0F;
            if (brakingDistance < std::abs(horizontalOffset) - ArrivalDistance)
            {
                intentions.direction.x = direction;
            }
            return intentions;
        }

        std::optional<InputIntentions> climbTowards(
            const Body& body,
            const SurfaceClimb& climb,
            glm::vec2 start,
            float deltaTime)
        {
            const glm::vec2 offset = start - feetOf(body.bounds);
            const float maximumStep = climb.config.speed * deltaTime;
            const bool alongCeiling = climb.surface == ClimbSurface::Ceiling;
            const float remaining = alongCeiling ? offset.x : offset.y;
            if (std::abs(remaining) <= FlyingArrivalDistance || maximumStep == 0.0F)
            {
                return std::nullopt;
            }
            InputIntentions approach;
            approach.climbGrip = ClimbGrip::Hold;
            const float direction = std::clamp(remaining / maximumStep, -1.0F, 1.0F);
            (alongCeiling ? approach.direction.x : approach.direction.y) = direction;
            return approach;
        }

        struct StepProgress
        {
            bool complete = false;
            InputIntentions intentions;
        };

        StepProgress followWalkStep(
            const Body& body,
            const PlatformerMovement& movement,
            PathFollower& follower,
            const Waypoint& waypoint)
        {
            if (stoppedAt(body, movement, waypoint.feet))
            {
                return {true, {}};
            }
            if (standsOffHeight(body, movement, waypoint.feet))
            {
                clearPath(follower);
                return {};
            }
            return {false, approachAndBrake(body, movement, waypoint.feet)};
        }

        StepProgress followAirborneStep(
            const Body& body,
            const PlatformerMovement& movement,
            const SurfaceClimb* climb,
            PathFollower& follower,
            const Waypoint& waypoint,
            glm::vec2 takeoff,
            float deltaTime)
        {
            if (waypoint.inputs.empty())
            {
                throw std::invalid_argument("Jump and fall path steps require an input program");
            }
            const bool letsGo = waypoint.inputs.front().intentions.climbGrip == ClimbGrip::Release;
            if (letsGo && climb == nullptr)
            {
                throw std::invalid_argument(
                    "A fall that lets go of a surface requires a climbing actor");
            }
            if (follower.programElapsed == 0.0F)
            {
                if (letsGo && climb->surface != ClimbSurface::None)
                {
                    if (const std::optional<InputIntentions> approach =
                            climbTowards(body, *climb, takeoff, deltaTime))
                    {
                        return {false, *approach};
                    }
                }
                else if (!letsGo && !stoppedAt(body, movement, takeoff))
                {
                    if (standsOffHeight(body, movement, takeoff))
                    {
                        clearPath(follower);
                        return {};
                    }
                    return {false, approachAndBrake(body, movement, takeoff)};
                }
            }

            const float programDuration = durationOf(waypoint.inputs);
            if (follower.programElapsed < programDuration)
            {
                const InputIntentions intentions =
                    replayInput(waypoint.inputs, follower.programElapsed);
                follower.programElapsed =
                    std::min(programDuration, follower.programElapsed + deltaTime);
                return {false, intentions};
            }
            if (!movement.grounded || std::abs(body.velocity.x) > StoppedSpeed)
            {
                return {};
            }
            if (std::abs(feetOf(body.bounds).y - waypoint.feet.y) > ArrivalDistance)
            {
                clearPath(follower);
                return {};
            }
            follower.programElapsed = 0.0F;
            return {true, {}};
        }

        StepProgress followClimbStep(
            const Body& body,
            const PlatformerMovement& movement,
            const SurfaceClimb& climb,
            PathFollower& follower,
            const Waypoint& waypoint,
            glm::vec2 start,
            float deltaTime)
        {
            if (waypoint.inputs.empty())
            {
                throw std::invalid_argument("Climb path steps require an input program");
            }
            if (follower.programElapsed == 0.0F)
            {
                if (climb.surface != ClimbSurface::None)
                {
                    if (const std::optional<InputIntentions> approach =
                            climbTowards(body, climb, start, deltaTime))
                    {
                        return {false, *approach};
                    }
                }
                else if (!movement.grounded)
                {
                    InputIntentions grab;
                    grab.climbGrip = ClimbGrip::Hold;
                    return {false, grab};
                }
                else if (!stoppedAt(body, movement, start))
                {
                    return {false, approachAndBrake(body, movement, start)};
                }
                else if (
                    waypoint.feet == start &&
                    waypoint.inputs.front().intentions.climbGrip == ClimbGrip::Hold)
                {
                    return {false, waypoint.inputs.front().intentions};
                }
            }

            const float duration = durationOf(waypoint.inputs);
            if (follower.programElapsed < duration)
            {
                const InputIntentions intentions =
                    replayInput(waypoint.inputs, follower.programElapsed);
                follower.programElapsed = std::min(duration, follower.programElapsed + deltaTime);
                return {false, intentions};
            }
            if (arrivedAt(feetOf(body.bounds), waypoint.feet))
            {
                follower.programElapsed = 0.0F;
                return {true, {}};
            }
            clearPath(follower);
            return {};
        }

        glm::vec2 stepStart(const NavigationPath& path, std::size_t index)
        {
            return index == 0 ? path.startFeet : path.waypoints[index - 1].feet;
        }
    }

    void setPath(PathFollower& follower, NavigationPath path)
    {
        follower.path = std::move(path);
        follower.nextStep = 0;
        follower.programElapsed = 0.0F;
    }

    void clearPath(PathFollower& follower)
    {
        follower.path.reset();
        follower.nextStep = 0;
        follower.programElapsed = 0.0F;
        follower.goal.reset();
        follower.routeStatus.reset();
    }

    bool pathComplete(const PathFollower& follower)
    {
        return follower.path.has_value() && follower.nextStep >= follower.path->waypoints.size();
    }

    InputIntentions followFlyingPath(
        const Aabb& bounds,
        const FlyingMovement& movement,
        PathFollower& follower,
        float deltaTime)
    {
        requireSeconds(deltaTime, "Flying path following time step");
        if (!isFiniteNonNegative(movement.config.speed))
        {
            throw std::invalid_argument(
                "Flying path following requires a finite, non-negative speed");
        }
        if (!follower.path.has_value())
        {
            return {};
        }
        const float maximumMovement = movement.config.speed * deltaTime;
        if (!std::isfinite(maximumMovement))
        {
            throw std::invalid_argument("Flying path movement must be finite");
        }
        const glm::vec2 feet = feetOf(bounds);
        while (follower.nextStep < follower.path->waypoints.size())
        {
            const Waypoint& waypoint = follower.path->waypoints[follower.nextStep];
            if (waypoint.traversal != Traversal::Fly)
            {
                throw std::invalid_argument("A flying actor requires flying path steps");
            }
            const glm::vec2 offset = waypoint.feet - feet;
            const float distance = glm::length(offset);
            if (distance > FlyingArrivalDistance)
            {
                InputIntentions intentions;
                intentions.direction = maximumMovement > 0.0F && distance <= maximumMovement
                                           ? offset / maximumMovement
                                           : glm::normalize(offset);
                return intentions;
            }
            ++follower.nextStep;
        }
        return {};
    }

    InputIntentions followPlatformerPath(
        const Body& body,
        const PlatformerMovement& movement,
        PathFollower& follower,
        float deltaTime,
        const SurfaceClimb* climb)
    {
        requireSeconds(deltaTime, "Platformer path following time step");
        if (!follower.path.has_value())
        {
            return {};
        }

        while (follower.nextStep < follower.path->waypoints.size())
        {
            const Waypoint& waypoint = follower.path->waypoints[follower.nextStep];
            const glm::vec2 start = stepStart(*follower.path, follower.nextStep);
            StepProgress progress;
            switch (waypoint.traversal)
            {
            case Traversal::Fly:
                throw std::invalid_argument("A platformer actor cannot follow a flying path step");
            case Traversal::Walk:
                progress = followWalkStep(body, movement, follower, waypoint);
                break;
            case Traversal::Climb:
                if (climb == nullptr)
                {
                    throw std::invalid_argument("A climb path requires a climbing actor");
                }
                progress =
                    followClimbStep(body, movement, *climb, follower, waypoint, start, deltaTime);
                break;
            case Traversal::Fall:
            case Traversal::Jump:
                progress =
                    followAirborneStep(body, movement, climb, follower, waypoint, start, deltaTime);
                break;
            }
            if (!progress.complete)
            {
                return progress.intentions;
            }
            ++follower.nextStep;
        }
        return {};
    }
}
