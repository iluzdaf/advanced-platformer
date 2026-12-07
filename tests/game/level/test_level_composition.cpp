#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <optional>
#include <stdexcept>
#include <string>

#include "level/level_composition.hpp"
#include "content/game_catalogs.hpp"
#include "content/item_catalog.hpp"
#include "content/room_pieces.hpp"
#include "advanced_platformer/inventory/inventory.hpp"
#include "advanced_platformer/movement/platformer_movement.hpp"
#include "advanced_platformer/movement/surface_climb.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/coordinates.hpp"
#include "advanced_platformer/world/level_exit.hpp"
#include "advanced_platformer/world/pickup.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "advanced_platformer/world/world.hpp"
#include "advanced_platformer/level/placements.hpp"
#include "advanced_platformer/level/room_pieces.hpp"
#include "support/actor_components.hpp"
#include "support/fixed_step.hpp"

TEST_CASE("A level's cells become the feet of those cells on its map", "[app][content]")
{
    const auto pieces =
        advanced_platformer::loadRoomPieceCatalog("tests/fixtures/rooms/opening/pieces.json");
    const auto gameCatalogs = advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs");
    const auto gameLevel = advanced_platformer::composeLevel(
        pieces, 1, 1, 0, gameCatalogs, advanced_platformer::composePlayer(gameCatalogs, 0));
    const int tileSize = gameLevel.map.tileSize();

    REQUIRE(gameLevel.playerSpawnFeet == advanced_platformer::feetInCell(tileSize, {12, 4}));
    REQUIRE(gameLevel.world.pickups().size() == 1);
    REQUIRE(
        advanced_platformer::feetOf(gameLevel.world.pickups().front().body.bounds) ==
        advanced_platformer::feetInCell(tileSize, {10, 4}));
    const auto& levelExit = gameLevel.world.exit();
    if (!levelExit.has_value())
    {
        throw std::logic_error("The opening level must have an exit");
    }
    REQUIRE(
        advanced_platformer::feetOf(levelExit->bounds) ==
        advanced_platformer::feetInCell(tileSize, {2, 4}));
}

TEST_CASE("A level composes an actor from its catalog definition", "[app][actors]")
{
    const auto pieces =
        advanced_platformer::loadRoomPieceCatalog("tests/fixtures/catalogs/pieces.json");
    const auto gameCatalogs = advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs");
    auto gameLevel = advanced_platformer::composeLevel(
        pieces, 1, 1, 0, gameCatalogs, advanced_platformer::composePlayer(gameCatalogs, 0));
    REQUIRE(gameLevel.world.actors().size() == 2);
    auto& actor = gameLevel.world.actors().front();
    REQUIRE(
        tests::component<advanced_platformer::PlatformerMovement>(actor).config.maximumSpeed == 23);
    REQUIRE(advanced_platformer::feetOf(actor.body.bounds).x == 152);
}

TEST_CASE("A new player's bag holds the starting items of its definition", "[app][actors]")
{
    auto gameCatalogs = advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs");
    gameCatalogs.actors.definitions.at(gameCatalogs.actors.player).startingItems = {
        {"key", 1}, {"medicine", 2}};
    const advanced_platformer::Actor player = advanced_platformer::composePlayer(gameCatalogs, 0);
    const advanced_platformer::Inventory bag =
        player.inventory.value_or(advanced_platformer::Inventory(0));
    REQUIRE(bag.count(advanced_platformer::itemDefinition(gameCatalogs.items, "key").id) == 1);
    REQUIRE(bag.count(advanced_platformer::itemDefinition(gameCatalogs.items, "medicine").id) == 2);
    REQUIRE(
        advanced_platformer::composePlayer(
            advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs"), 0)
            .inventory.value_or(advanced_platformer::Inventory(1))
            .slots()
            .front() == std::nullopt);
}

TEST_CASE("A climber placed off the ground spawns clinging to a ceiling or wall", "[app][actors]")
{
    const auto pieces =
        advanced_platformer::loadRoomPieceCatalog("tests/fixtures/rooms/climber_spawn/pieces.json");
    const auto gameCatalogs = advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs");
    const auto level = advanced_platformer::composeLevel(
        pieces, 1, 1, 0, gameCatalogs, advanced_platformer::composePlayer(gameCatalogs, 0));
    const auto surfaceOf = [&level](const std::string& placement)
    {
        for (const auto& actor : level.world.actors())
        {
            const auto id = level.actorPlacementIds.find(actor.id.value);
            if (id != level.actorPlacementIds.end() && id->second.ends_with(placement) &&
                actor.surfaceClimb.has_value())
            {
                return actor.surfaceClimb->surface;
            }
        }
        throw std::logic_error("The climber spawn fixture must place " + placement);
    };

    REQUIRE(surfaceOf("test_climber_ceiling") == advanced_platformer::ClimbSurface::Ceiling);
    REQUIRE(surfaceOf("test_climber_wall") == advanced_platformer::ClimbSurface::LeftWall);
}

TEST_CASE("Level composition reports unknown actor definitions", "[app][actors]")
{
    const auto pieces =
        advanced_platformer::loadRoomPieceCatalog("tests/fixtures/rooms/unknown_actor/pieces.json");
    const auto gameCatalogs = advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs");
    REQUIRE_THROWS_WITH(
        advanced_platformer::composeLevel(
            pieces, 1, 1, 0, gameCatalogs, advanced_platformer::composePlayer(gameCatalogs, 0)),
        Catch::Matchers::ContainsSubstring("Level 1 (seed 1): actor '") &&
            Catch::Matchers::ContainsSubstring("unknown actor definition 'missing'"));
}

namespace
{
    advanced_platformer::GameCatalogs patrolPlacementCatalogs()
    {
        auto catalogs = advanced_platformer::loadGameCatalogs("tests/fixtures/catalogs");
        catalogs.pieces = advanced_platformer::loadRoomPieceCatalog(
            "tests/fixtures/rooms/patrol_placement/pieces.json");
        return catalogs;
    }

    advanced_platformer::RoomPiece& startPiece(advanced_platformer::GameCatalogs& catalogs)
    {
        for (auto& piece : catalogs.pieces.pieces)
        {
            if (piece.name == "start")
            {
                return piece;
            }
        }
        throw std::logic_error("The patrol placement fixture must have a start piece");
    }
}

TEST_CASE(
    "Room pieces pass when every placement stands clear on reachable ground",
    "[app][generation]")
{
    REQUIRE_NOTHROW(
        advanced_platformer::validateRoomPieces(
            patrolPlacementCatalogs(), tests::FixedStepSeconds));
}

TEST_CASE("A room piece rejects a patrol its NPC cannot reach", "[app][generation]")
{
    auto catalogs = patrolPlacementCatalogs();
    startPiece(catalogs).actors.front().patrol =
        advanced_platformer::PatrolPlacement{{1, 4}, {6, 4}};

    REQUIRE_THROWS_WITH(
        advanced_platformer::validateRoomPieces(catalogs, tests::FixedStepSeconds),
        "Room piece 'start': actor 'test_guard_1': cannot reach its second patrol point");
}

TEST_CASE("A room piece rejects placements inside its walls", "[app][generation]")
{
    auto catalogs = patrolPlacementCatalogs();
    advanced_platformer::RoomPiece& start = startPiece(catalogs);

    SECTION("actor")
    {
        start.actors.front().spawn = {5, 4};
        REQUIRE_THROWS_WITH(
            advanced_platformer::validateRoomPieces(catalogs, tests::FixedStepSeconds),
            "Room piece 'start': actor 'test_guard_1': spawn overlaps a blocked tile");
    }

    SECTION("pickup")
    {
        start.pickups.push_back({"medicine_box_1", "medicine_box", {5, 3}});
        REQUIRE_THROWS_WITH(
            advanced_platformer::validateRoomPieces(catalogs, tests::FixedStepSeconds),
            "Room piece 'start': pickup 'medicine_box_1': spawn overlaps a blocked tile");
    }
}

TEST_CASE("A room piece rejects a climber with nothing to cling to", "[app][generation]")
{
    auto catalogs = patrolPlacementCatalogs();
    startPiece(catalogs).actors.push_back({"test_climber_1", "test_climber", {2, 2}, std::nullopt});

    REQUIRE_THROWS_WITH(
        advanced_platformer::validateRoomPieces(catalogs, tests::FixedStepSeconds),
        "Room piece 'start': actor 'test_climber_1': spawn has no ground, wall or ceiling to "
        "cling to");
}

TEST_CASE("A room piece rejects a flyer that spawns resting on a tile", "[app][generation]")
{
    auto catalogs = patrolPlacementCatalogs();
    startPiece(catalogs).actors.push_back({"test_flyer_1", "test_flyer", {1, 4}, std::nullopt});

    REQUIRE_THROWS_WITH(
        advanced_platformer::validateRoomPieces(catalogs, tests::FixedStepSeconds),
        "Room piece 'start': actor 'test_flyer_1': flies, so it must spawn in open air, not on "
        "a tile");
}
