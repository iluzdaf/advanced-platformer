#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <stdexcept>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/movement/platformer_movement.hpp"
#include "advanced_platformer/physics/body.hpp"
#include "advanced_platformer/physics/collision.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "support/require_near.hpp"
#include "support/tile_map_builder.hpp"

namespace
{
    using advanced_platformer::Body;
    using advanced_platformer::Facing;
    using advanced_platformer::InputIntentions;
    using advanced_platformer::PlatformerMovement;
    using advanced_platformer::TileMap;

    constexpr int MapWidth = 20;
    constexpr int MapHeight = 8;
    constexpr float FloorTop = 112.0F;

    TileMap makeFloorMap()
    {
        std::vector<std::string> rows(MapHeight - 1, std::string(MapWidth, '.'));
        rows.emplace_back(MapWidth, '#');
        return tests::TileMapBuilder(rows);
    }

    PlatformerMovement makeMovement()
    {
        PlatformerMovement movement;
        movement.config.maximumSpeed = 100.0F;
        movement.config.groundAcceleration = 200.0F;
        movement.config.airAcceleration = 100.0F;
        movement.config.groundDeceleration = 50.0F;
        movement.config.jumpSpeed = 200.0F;
        movement.config.gravity = 100.0F;
        movement.config.jumpReleaseGravity = 300.0F;
        movement.config.maximumFallSpeed = 600.0F;
        movement.config.coyoteDuration = 0.1F;
        movement.config.jumpBufferDuration = 0.1F;
        return movement;
    }

    Body bodyOnFloor()
    {
        return {{{80.0F, FloorTop - 12.0F}, {12.0F, 12.0F}}, {0.0F, 0.0F}};
    }

    constexpr float LedgeTop = 80.0F;
    constexpr float LedgeFace = 160.0F;

    std::vector<std::string> ledgeRows()
    {
        std::vector<std::string> rows(5, std::string(MapWidth, '.'));
        rows.emplace_back("..........##########");
        rows.emplace_back("..........##########");
        rows.emplace_back(MapWidth, '#');
        return rows;
    }

    Body bodyBesideLedge(float feetBelowLedge, float height = 12.0F)
    {
        return {
            {{LedgeFace - 12.0F, LedgeTop + feetBelowLedge - height}, {12.0F, height}},
            {0.0F, 0.0F}};
    }

    PlatformerMovement makeMantlingMovement()
    {
        PlatformerMovement movement = makeMovement();
        movement.config.mantleHeight = 12.0F;
        movement.config.mantleDuration = 0.15F;
        return movement;
    }

    InputIntentions pressingRight()
    {
        InputIntentions intentions;
        intentions.direction.x = 1.0F;
        intentions.jumpHeld = true;
        return intentions;
    }

}

TEST_CASE("Movement configs are equal in every field or not at all", "[movement][platformer]")
{
    const advanced_platformer::PlatformerMovementConfig config;
    advanced_platformer::PlatformerMovementConfig other;
    REQUIRE(config == other);
    REQUIRE_FALSE(config != other);
    other.jumpBufferDuration += 0.01F;
    REQUIRE(config != other);
    REQUIRE_FALSE(config == other);
}

TEST_CASE("Ground movement accelerates and decelerates", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body = bodyOnFloor();
    PlatformerMovement movement = makeMovement();
    movement.grounded = true;

    InputIntentions intentions;
    intentions.direction.x = 1.0F;
    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, 20.0F);
    REQUIRE_NEAR(body.bounds.topLeft.x, 82.0F);
    REQUIRE(movement.grounded);

    intentions.direction.x = 0.0F;
    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, 15.0F);
}

TEST_CASE("Ledge avoidance cannot skip a gap in either direction", "[movement][platformer]")
{
    const TileMap map = tests::TileMapBuilder({"........", "........", "###..###"});
    float side = 1.0F;
    SECTION("Walking right")
    {
        side = 1.0F;
    }
    SECTION("Walking left")
    {
        side = -1.0F;
    }
    const float start = side > 0.0F ? 18.0F : 98.0F;
    Body body{{{start, 20.0F}, {12.0F, 12.0F}}, {side * 400.0F, 0.0F}};
    PlatformerMovement movement;
    movement.config.maximumSpeed = 400.0F;
    movement.grounded = true;
    InputIntentions intentions;
    intentions.direction.x = side;
    intentions.avoidLedges = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE(movement.blocked);
    REQUIRE(movement.grounded);
    REQUIRE(body.bounds.topLeft.x == start);
    REQUIRE(body.velocity.x == 0.0F);
}

TEST_CASE("Ledge avoidance is opt-in and does not prevent jumping", "[movement][platformer]")
{
    const TileMap map =
        tests::TileMapBuilder({"........", "........", "###.....", "........", "########"});
    Body body{{{36.0F, 20.0F}, {12.0F, 12.0F}}, {100.0F, 0.0F}};
    PlatformerMovement movement;
    movement.grounded = true;
    InputIntentions intentions;
    intentions.direction.x = 1.0F;
    SECTION("Ordinary walking can leave the floor")
    {
    }
    SECTION("A requested jump bypasses the ledge guard")
    {
        intentions.avoidLedges = true;
        intentions.jumpPressed = true;
        intentions.jumpHeld = true;
    }

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_FALSE(movement.blocked);
    REQUIRE(body.bounds.topLeft.x > 36.0F);
    REQUIRE(body.velocity.x > 0.0F);
}

TEST_CASE("Air movement uses its separate acceleration", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body{{{80.0F, 40.0F}, {12.0F, 12.0F}}, {0.0F, 0.0F}};
    PlatformerMovement movement = makeMovement();
    InputIntentions intentions;
    intentions.direction.x = -1.0F;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, -10.0F);
    REQUIRE_NEAR(body.velocity.y, 10.0F);
    REQUIRE_FALSE(movement.grounded);

    intentions.direction.x = 0.0F;
    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, -10.0F);
}

TEST_CASE("Horizontal acceleration stops at maximum speed", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body = bodyOnFloor();
    PlatformerMovement movement = makeMovement();
    movement.grounded = true;
    InputIntentions intentions;
    intentions.direction.x = 1.0F;

    for (int update = 0; update < 10; ++update)
    {
        advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);
    }

    REQUIRE_NEAR(body.velocity.x, movement.config.maximumSpeed);
}

TEST_CASE("Grounded actors can jump", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body = bodyOnFloor();
    PlatformerMovement movement = makeMovement();
    movement.grounded = true;
    InputIntentions intentions;
    intentions.jumpPressed = true;
    intentions.jumpHeld = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.y, -190.0F);
    REQUIRE(body.bounds.topLeft.y < FloorTop - body.bounds.size.y);
    REQUIRE_FALSE(movement.grounded);
    REQUIRE(movement.coyoteRemaining == 0.0F);
    REQUIRE(movement.jumpBufferRemaining == 0.0F);
}

TEST_CASE("Grounded jumping does not require assistance timers", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body = bodyOnFloor();
    PlatformerMovement movement = makeMovement();
    movement.grounded = true;
    movement.config.coyoteDuration = 0.0F;
    movement.config.jumpBufferDuration = 0.0F;
    InputIntentions intentions;
    intentions.jumpPressed = true;
    intentions.jumpHeld = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE(body.velocity.y < 0.0F);
    REQUIRE_FALSE(movement.grounded);
}

TEST_CASE("Coyote time permits a jump shortly after leaving ground", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body{{{80.0F, 40.0F}, {12.0F, 12.0F}}, {0.0F, 0.0F}};
    PlatformerMovement movement = makeMovement();
    movement.coyoteRemaining = 0.05F;
    InputIntentions intentions;
    intentions.jumpPressed = true;
    intentions.jumpHeld = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.01F);

    REQUIRE_NEAR(body.velocity.y, -199.0F);
}

TEST_CASE("Expired coyote time does not permit a jump", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body{{{80.0F, 40.0F}, {12.0F, 12.0F}}, {0.0F, 0.0F}};
    PlatformerMovement movement = makeMovement();
    movement.coyoteRemaining = 0.005F;
    InputIntentions intentions;
    intentions.jumpPressed = true;
    intentions.jumpHeld = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.01F);

    REQUIRE_NEAR(body.velocity.y, 1.0F);
    REQUIRE(movement.jumpBufferRemaining > 0.0F);
}

TEST_CASE("A buffered jump starts after landing", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body{{{80.0F, FloorTop - 13.0F}, {12.0F, 12.0F}}, {0.0F, 30.0F}};
    PlatformerMovement movement = makeMovement();
    InputIntentions intentions;
    intentions.jumpPressed = true;
    intentions.jumpHeld = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE(movement.grounded);
    REQUIRE(movement.jumpBufferRemaining > 0.0F);

    intentions.jumpPressed = false;
    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.01F);

    REQUIRE(body.velocity.y < 0.0F);
    REQUIRE_FALSE(movement.grounded);
    REQUIRE(movement.jumpBufferRemaining == 0.0F);
}

TEST_CASE("Releasing jump early produces a shorter jump", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body heldBody{{{60.0F, 60.0F}, {12.0F, 12.0F}}, {0.0F, -100.0F}};
    Body releasedBody = heldBody;
    PlatformerMovement heldMovement = makeMovement();
    PlatformerMovement releasedMovement = heldMovement;
    InputIntentions heldIntentions;
    heldIntentions.jumpHeld = true;
    InputIntentions releasedIntentions;

    advanced_platformer::updatePlatformerMovement(
        map, heldBody, heldMovement, heldIntentions, 0.1F);
    advanced_platformer::updatePlatformerMovement(
        map, releasedBody, releasedMovement, releasedIntentions, 0.1F);

    REQUIRE_NEAR(heldBody.velocity.y, -90.0F);
    REQUIRE_NEAR(releasedBody.velocity.y, -70.0F);
    REQUIRE(releasedBody.bounds.topLeft.y > heldBody.bounds.topLeft.y);
}

TEST_CASE(
    "A falling actor holding jump into a wall pulls up onto a ledge within reach",
    "[movement][platformer][mantle]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    Body body = bodyBesideLedge(8.0F);
    PlatformerMovement movement = makeMantlingMovement();

    advanced_platformer::updatePlatformerMovement(map, body, movement, pressingRight(), 0.01F);

    REQUIRE(movement.mantle.has_value());
    REQUIRE_FALSE(movement.grounded);

    for (int tick = 0; tick < 20 && movement.mantle.has_value(); ++tick)
    {
        advanced_platformer::updatePlatformerMovement(map, body, movement, pressingRight(), 0.01F);
    }

    REQUIRE_FALSE(movement.mantle.has_value());
    REQUIRE(movement.grounded);
    REQUIRE_NEAR(body.bounds.topLeft.x, LedgeFace);
    REQUIRE_NEAR(body.bounds.topLeft.y + body.bounds.size.y, LedgeTop);
    REQUIRE(body.velocity == glm::vec2{0.0F, 0.0F});
}

TEST_CASE("A mantle rises first and then moves onto the ledge", "[movement][platformer][mantle]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    Body body = bodyBesideLedge(8.0F);
    PlatformerMovement movement = makeMantlingMovement();
    advanced_platformer::updatePlatformerMovement(map, body, movement, pressingRight(), 0.01F);
    const float startX = body.bounds.topLeft.x;

    advanced_platformer::updatePlatformerMovement(map, body, movement, pressingRight(), 0.03F);

    REQUIRE_NEAR(body.bounds.topLeft.x, startX);
    REQUIRE(body.velocity.y < 0.0F);

    advanced_platformer::updatePlatformerMovement(map, body, movement, pressingRight(), 0.08F);

    REQUIRE(body.bounds.topLeft.x > startX);
    REQUIRE_NEAR(body.bounds.topLeft.y + body.bounds.size.y, LedgeTop);
}

TEST_CASE(
    "A mantle needs a ledge within reach, jump held into the wall and no rise",
    "[movement][platformer][mantle]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeMantlingMovement();
    Body body = bodyBesideLedge(8.0F);
    InputIntentions intentions = pressingRight();

    SECTION("The ledge is beyond reach")
    {
        body = bodyBesideLedge(14.0F);
    }
    SECTION("The actor is not pressing into the wall")
    {
        intentions.direction.x = 0.0F;
    }
    SECTION("The actor is not holding jump")
    {
        intentions.jumpHeld = false;
    }
    SECTION("The actor is still rising")
    {
        body.velocity.y = -100.0F;
    }
    SECTION("Mantling is off")
    {
        movement.config.mantleHeight = 0.0F;
    }

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.01F);

    REQUIRE_FALSE(movement.mantle.has_value());
}

TEST_CASE("A mantle needs room for the body above the ledge", "[movement][platformer][mantle]")
{
    std::vector<std::string> rows = ledgeRows();
    rows[3][10] = '#';
    const TileMap map = tests::TileMapBuilder(rows);
    Body body = bodyBesideLedge(8.0F, 20.0F);
    PlatformerMovement movement = makeMantlingMovement();

    advanced_platformer::updatePlatformerMovement(map, body, movement, pressingRight(), 0.01F);

    REQUIRE_FALSE(movement.mantle.has_value());
}

TEST_CASE("Falling speed is limited by terminal velocity", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body{{{80.0F, 20.0F}, {12.0F, 12.0F}}, {0.0F, 590.0F}};
    PlatformerMovement movement = makeMovement();

    advanced_platformer::updatePlatformerMovement(map, body, movement, {}, 0.01F);

    REQUIRE_NEAR(body.velocity.y, 591.0F);

    advanced_platformer::updatePlatformerMovement(map, body, movement, {}, 0.1F);

    REQUIRE_NEAR(body.velocity.y, 600.0F);
}

TEST_CASE("Tile contacts stop velocity and update grounded state", "[movement][platformer]")
{
    const TileMap map = tests::TileMapBuilder(
        {"...#....", "...#....", "...#....", "...#....", "...#....", "########"});
    Body body{{{20.0F, 60.0F}, {12.0F, 12.0F}}, {200.0F, 100.0F}};
    PlatformerMovement movement = makeMovement();
    movement.config.airAcceleration = 0.0F;
    InputIntentions intentions;
    intentions.direction.x = 1.0F;

    const advanced_platformer::CollisionContacts contacts =
        advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.2F);

    REQUIRE(contacts.right);
    REQUIRE(contacts.ground);
    REQUIRE(body.velocity.x == 0.0F);
    REQUIRE(body.velocity.y == 0.0F);
    REQUIRE(movement.grounded);
}

TEST_CASE("Invalid movement configuration and time steps are rejected", "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body = bodyOnFloor();
    PlatformerMovement movement = makeMovement();

    REQUIRE_NOTHROW(advanced_platformer::updatePlatformerMovement(map, body, movement, {}, 0.0F));
    REQUIRE_THROWS_AS(
        advanced_platformer::updatePlatformerMovement(map, body, movement, {}, -0.1F),
        std::invalid_argument);

    movement.config.maximumFallSpeed = -1.0F;
    REQUIRE_THROWS_AS(
        advanced_platformer::updatePlatformerMovement(map, body, movement, {}, 0.1F),
        std::invalid_argument);
}

TEST_CASE("Facing follows aim first, then movement, then stays put", "[movement][facing]")
{
    InputIntentions intentions;
    REQUIRE(advanced_platformer::facingFor(intentions, Facing::Left) == Facing::Left);
    REQUIRE(advanced_platformer::facingFor(intentions, Facing::Right) == Facing::Right);

    intentions.direction.x = -1.0F;
    REQUIRE(advanced_platformer::facingFor(intentions, Facing::Right) == Facing::Left);

    intentions.aimDirection = {1.0F, -1.0F};
    REQUIRE(advanced_platformer::facingFor(intentions, Facing::Left) == Facing::Right);

    intentions.aimDirection = {0.0F, -1.0F};
    REQUIRE(advanced_platformer::facingFor(intentions, Facing::Right) == Facing::Left);
}
