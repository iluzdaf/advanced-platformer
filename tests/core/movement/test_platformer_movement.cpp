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
        movement.config.groundTurnAcceleration = 400.0F;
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

    Body fallingBesideLedge(float top)
    {
        return {{{LedgeFace - 12.0F, top}, {12.0F, 20.0F}}, {0.0F, 300.0F}};
    }

    PlatformerMovement makeGrabbingMovement()
    {
        PlatformerMovement movement = makeMovement();
        movement.config.grabsLedges = true;
        movement.config.ledgeClimbDuration = 0.15F;
        return movement;
    }

    InputIntentions pressing(float x, float y = 0.0F)
    {
        InputIntentions intentions;
        intentions.direction = {x, y};
        return intentions;
    }

    void hangFromLedge(const TileMap& map, Body& body, PlatformerMovement& movement)
    {
        body = fallingBesideLedge(LedgeTop - 2.0F);
        advanced_platformer::updatePlatformerMovement(map, body, movement, pressing(1.0F), 0.01F);
    }

    void stepWhileOnLedge(
        const TileMap& map,
        Body& body,
        PlatformerMovement& movement,
        const InputIntentions& intentions)
    {
        for (int tick = 0; tick < 30 && movement.ledge.has_value(); ++tick)
        {
            advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.01F);
        }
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

TEST_CASE(
    "Pressing against the motion on the ground uses the turn acceleration",
    "[movement][platformer]")
{
    const TileMap map = makeFloorMap();
    Body body = bodyOnFloor();
    body.velocity.x = 60.0F;
    PlatformerMovement movement = makeMovement();
    movement.grounded = true;

    InputIntentions intentions;
    intentions.direction.x = -1.0F;
    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, 20.0F);

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, -20.0F);

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.1F);

    REQUIRE_NEAR(body.velocity.x, -40.0F);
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
    "A falling actor pressing into a wall catches the ledge and hangs",
    "[movement][platformer][ledge]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeGrabbingMovement();
    Body body;

    hangFromLedge(map, body, movement);

    REQUIRE(movement.ledge.has_value());
    REQUIRE_FALSE(movement.grounded);
    REQUIRE_NEAR(body.bounds.topLeft.y, LedgeTop);
    REQUIRE(body.velocity == glm::vec2{0.0F, 0.0F});

    for (int tick = 0; tick < 50; ++tick)
    {
        advanced_platformer::updatePlatformerMovement(map, body, movement, pressing(0.0F), 0.01F);
    }

    REQUIRE(movement.ledge.has_value());
    REQUIRE_NEAR(body.bounds.topLeft.y, LedgeTop);
}

TEST_CASE(
    "Holding toward the ledge climbs over after a short hang",
    "[movement][platformer][ledge]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeGrabbingMovement();
    Body body;
    hangFromLedge(map, body, movement);

    for (int tick = 0; tick < 15; ++tick)
    {
        advanced_platformer::updatePlatformerMovement(map, body, movement, pressing(1.0F), 0.01F);
    }

    REQUIRE(movement.ledge.has_value());
    const bool climbing = movement.ledge.has_value() && movement.ledge->climbing;
    REQUIRE_FALSE(climbing);

    stepWhileOnLedge(map, body, movement, pressing(1.0F));

    REQUIRE(movement.grounded);
    REQUIRE_NEAR(body.bounds.topLeft.y + body.bounds.size.y, LedgeTop);
}

TEST_CASE(
    "A hanging actor climbs over with a fresh press toward the ledge",
    "[movement][platformer][ledge]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeGrabbingMovement();
    Body body;
    hangFromLedge(map, body, movement);

    advanced_platformer::updatePlatformerMovement(map, body, movement, pressing(0.0F), 0.01F);
    advanced_platformer::updatePlatformerMovement(map, body, movement, pressing(1.0F), 0.01F);
    advanced_platformer::updatePlatformerMovement(map, body, movement, pressing(1.0F), 0.03F);

    REQUIRE(movement.ledge.has_value());
    REQUIRE(body.velocity.y < 0.0F);

    stepWhileOnLedge(map, body, movement, pressing(1.0F));

    REQUIRE_FALSE(movement.ledge.has_value());
    REQUIRE(movement.grounded);
    REQUIRE_NEAR(body.bounds.topLeft.x, LedgeFace);
    REQUIRE_NEAR(body.bounds.topLeft.y + body.bounds.size.y, LedgeTop);
}

TEST_CASE("Jump climbs over a ledge without jumping after", "[movement][platformer][ledge]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeGrabbingMovement();
    Body body;
    hangFromLedge(map, body, movement);
    InputIntentions jump = pressing(1.0F);
    jump.jumpPressed = true;
    jump.jumpHeld = true;

    advanced_platformer::updatePlatformerMovement(map, body, movement, jump, 0.01F);
    stepWhileOnLedge(map, body, movement, {});
    advanced_platformer::updatePlatformerMovement(map, body, movement, {}, 0.01F);

    REQUIRE(movement.grounded);
    REQUIRE_NEAR(body.bounds.topLeft.y + body.bounds.size.y, LedgeTop);
}

TEST_CASE("Pressing down or away lets go of a ledge", "[movement][platformer][ledge]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeGrabbingMovement();
    Body body;
    hangFromLedge(map, body, movement);
    InputIntentions letGo = pressing(-1.0F);
    InputIntentions afterwards = pressing(0.0F);

    SECTION("Down, still pressing toward the wall")
    {
        letGo = pressing(1.0F, 1.0F);
        afterwards = pressing(1.0F, 1.0F);
    }
    SECTION("Away from the wall")
    {
        afterwards = pressing(-1.0F);
    }

    advanced_platformer::updatePlatformerMovement(map, body, movement, letGo, 0.01F);
    for (int tick = 0; tick < 10; ++tick)
    {
        advanced_platformer::updatePlatformerMovement(map, body, movement, afterwards, 0.01F);
    }

    REQUIRE_FALSE(movement.ledge.has_value());
    REQUIRE(body.bounds.topLeft.y > LedgeTop);
}

TEST_CASE(
    "A ledge is caught only when falling past it while pressing toward it",
    "[movement][platformer][ledge]")
{
    const TileMap map = tests::TileMapBuilder(ledgeRows());
    PlatformerMovement movement = makeGrabbingMovement();
    Body body = fallingBesideLedge(LedgeTop - 2.0F);
    InputIntentions intentions = pressing(1.0F);

    SECTION("The actor is not pressing into the wall")
    {
        intentions = pressing(0.0F);
    }
    SECTION("The actor is holding down")
    {
        intentions = pressing(1.0F, 1.0F);
    }
    SECTION("The actor is rising")
    {
        body.velocity.y = -100.0F;
    }
    SECTION("The actor is already below the ledge top")
    {
        body = fallingBesideLedge(LedgeTop + 1.0F);
    }
    SECTION("The actor does not grab ledges")
    {
        movement.config.grabsLedges = false;
    }

    advanced_platformer::updatePlatformerMovement(map, body, movement, intentions, 0.01F);

    REQUIRE_FALSE(movement.ledge.has_value());
}

TEST_CASE("A ledge with no room to climb onto is not caught", "[movement][platformer][ledge]")
{
    std::vector<std::string> rows = ledgeRows();
    rows[3][10] = '#';
    const TileMap map = tests::TileMapBuilder(rows);
    PlatformerMovement movement = makeGrabbingMovement();
    Body body;

    hangFromLedge(map, body, movement);

    REQUIRE_FALSE(movement.ledge.has_value());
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
