#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <format>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "advanced_platformer/level/level_generator.hpp"
#include "advanced_platformer/level/placements.hpp"
#include "advanced_platformer/level/room_pieces.hpp"
#include "content/room_pieces.hpp"
#include "advanced_platformer/math/coordinates.hpp"

namespace
{
    using advanced_platformer::Cell;
    using advanced_platformer::GeneratedLevel;
    using advanced_platformer::RoomPieces;

    constexpr const char* FixturePieces = "tests/fixtures/rooms/rooms/pieces.json";

    RoomPieces fixtureCatalog(
        advanced_platformer::GridSize grid,
        int rooms,
        int mainRoutePercent = 60,
        int sideBranchRooms = 2)
    {
        RoomPieces catalog = advanced_platformer::loadRoomPieceCatalog(FixturePieces);
        catalog.run = {
            .grid = grid,
            .firstRooms = rooms,
            .roomsPerLevel = 0,
            .maxRooms = rooms,
            .mainRoutePercent = mainRoutePercent,
            .sideBranchRooms = sideBranchRooms};
        return catalog;
    }

    const advanced_platformer::GeneratedRoom& roomWith(
        const GeneratedLevel& level,
        const std::string& piece)
    {
        return *std::ranges::find(level.rooms, piece, &advanced_platformer::GeneratedRoom::piece);
    }
}

namespace
{
    std::string placementText(const std::string& id, Cell cell)
    {
        return std::format("{}@{},{};", id, cell.x, cell.y);
    }

    std::string levelText(const GeneratedLevel& level)
    {
        std::string text;
        for (const std::string& row : level.mapRows)
        {
            text += row + '\n';
        }
        text += placementText("player", level.playerSpawn);
        text += placementText("exit", level.exit.spawn);
        for (const advanced_platformer::ActorPlacement& actor : level.actors)
        {
            text += placementText(actor.id, actor.spawn);
        }
        for (const advanced_platformer::PickupPlacement& pickup : level.pickups)
        {
            text += placementText(pickup.id, pickup.spawn);
        }
        return text;
    }
}

TEST_CASE("The same seed generates the same level", "[app][content][generation]")
{
    const RoomPieces catalog = fixtureCatalog({5, 1}, 5);
    const std::string first =
        levelText(advanced_platformer::generateLevel(catalog, 1, 7, "pieces.json"));

    REQUIRE(levelText(advanced_platformer::generateLevel(catalog, 1, 7, "pieces.json")) == first);
    std::set<std::string> levels;
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        levels.insert(
            levelText(advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json")));
    }
    REQUIRE(levels.size() > 1);
}

TEST_CASE("Stitched rooms share the wall between them", "[app][content][generation]")
{
    const RoomPieces catalog = fixtureCatalog({5, 1}, 5);
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        const GeneratedLevel level =
            advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json");
        INFO("seed " << seed);

        REQUIRE(level.mapRows.size() == 6);
        REQUIRE(level.mapRows.front().size() == 5 * 7 + 1);
        REQUIRE(level.mapRows.front() == std::string(36, '#'));
        REQUIRE(level.mapRows.back() == std::string(36, '#'));
        for (int row = 2; row <= 4; ++row)
        {
            const std::string& line = level.mapRows[static_cast<std::size_t>(row)];
            REQUIRE(line[0] == '#');
            REQUIRE(line[7] == '.');
            REQUIRE(line[14] == '.');
            REQUIRE(line[21] == '.');
            REQUIRE(line[28] == '.');
            REQUIRE(line[35] == '#');
        }
        REQUIRE(level.playerSpawn.y == 4);
        REQUIRE((level.playerSpawn.x == 15 || level.playerSpawn.x == 20));
        REQUIRE(level.exit.definitionName == "test_door");
        REQUIRE(level.actors.size() == 2);
        std::vector<Cell> guards;
        for (const advanced_platformer::ActorPlacement& actor : level.actors)
        {
            REQUIRE(actor.definitionName == "test_guard");
            REQUIRE(actor.id.ends_with("_test_guard_1"));
            guards.push_back(actor.spawn);
        }
        REQUIRE(std::ranges::count(guards, Cell{13, 4}) == 1);
        REQUIRE(std::ranges::count(guards, Cell{27, 4}) == 1);
        REQUIRE(level.pickups.size() == 1);
        REQUIRE(level.pickups.front().id.ends_with("_medicine_box_1"));
        if (level.exit.spawn == Cell{34, 4})
        {
            REQUIRE(level.pickups.front().spawn == Cell{5, 4});
        }
        else
        {
            REQUIRE(level.exit.spawn == Cell{1, 4});
            REQUIRE(level.pickups.front().spawn == Cell{30, 4});
        }
    }
}

TEST_CASE("A generated level names the piece in each room", "[app][content][generation]")
{
    const RoomPieces catalog = fixtureCatalog({5, 1}, 5);
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        const GeneratedLevel level =
            advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json");
        INFO("seed " << seed);

        REQUIRE(level.rooms.size() == 5);
        REQUIRE(level.rooms.front().piece == "start");
        REQUIRE(level.rooms.front().origin == Cell{14, 0});
        std::multiset<std::string> pieces;
        std::set<int> columns;
        for (const advanced_platformer::GeneratedRoom& room : level.rooms)
        {
            REQUIRE(room.size.width == 8);
            REQUIRE(room.size.height == 6);
            REQUIRE(room.origin.y == 0);
            pieces.insert(room.piece);
            columns.insert(room.origin.x);
        }
        REQUIRE(pieces == std::multiset<std::string>{"exit", "hall", "hall", "start", "store"});
        REQUIRE(columns == std::set<int>{0, 7, 14, 21, 28});
    }
}

TEST_CASE("The exit ends a main route of the run's share of rooms", "[app][content][generation]")
{
    const RoomPieces catalog = fixtureCatalog({9, 1}, 5);
    std::set<int> exitSides;
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        const GeneratedLevel level =
            advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json");
        INFO("seed " << seed);

        const int start = roomWith(level, "start").origin.x;
        const int exit = roomWith(level, "exit").origin.x;
        REQUIRE(std::abs(exit - start) == 2 * 7);
        exitSides.insert(exit > start ? 1 : -1);
    }
    REQUIRE(exitSides.size() == 2);
}

TEST_CASE("Side branches grow no longer than the run allows", "[app][content][generation]")
{
    REQUIRE_NOTHROW(
        advanced_platformer::generateLevel(fixtureCatalog({9, 1}, 7, 50, 3), 1, 1, "pieces.json"));
    REQUIRE_THROWS_WITH(
        advanced_platformer::generateLevel(fixtureCatalog({9, 1}, 7, 50, 2), 1, 1, "pieces.json"),
        "Could not grow 7 rooms with a 4-room main route and 0 closed loops in a 9 by 1 grid");
}

namespace
{
    std::string pieceNameFor(advanced_platformer::RoomRole role, unsigned doorBits)
    {
        return std::format("{}_{}", static_cast<int>(role), doorBits);
    }

    RoomPieces everyDoorCatalog(int rooms, int loops)
    {
        using advanced_platformer::RoomRole;
        RoomPieces catalog = fixtureCatalog({9, 7}, rooms);
        catalog.run.loops = loops;
        const std::vector<advanced_platformer::RoomPiece> shipped = catalog.pieces;
        catalog.pieces.clear();
        for (const RoomRole role : {RoomRole::Start, RoomRole::Exit, RoomRole::Corridor})
        {
            advanced_platformer::RoomPiece piece =
                *std::ranges::find(shipped, role, &advanced_platformer::RoomPiece::role);
            for (unsigned bits = 1; bits < 16; ++bits)
            {
                piece.name = pieceNameFor(role, bits);
                piece.doors.bits = static_cast<std::uint8_t>(bits);
                piece.mirror = false;
                catalog.pieces.push_back(piece);
            }
        }
        return catalog;
    }

    unsigned doorBitsOf(const advanced_platformer::GeneratedRoom& room)
    {
        return static_cast<unsigned>(std::stoi(room.piece.substr(room.piece.find('_') + 1)));
    }

    int doorsBetweenRooms(const GeneratedLevel& level)
    {
        int sides = 0;
        for (const advanced_platformer::GeneratedRoom& room : level.rooms)
        {
            sides += std::popcount(doorBitsOf(room));
        }
        return sides / 2;
    }
}

TEST_CASE("A level closes as many loops as the run asks for", "[app][content][generation]")
{
    constexpr int Rooms = 12;
    for (const int loops : {0, 1, 2})
    {
        const RoomPieces catalog = everyDoorCatalog(Rooms, loops);
        for (std::uint32_t seed = 1; seed <= 20; ++seed)
        {
            const GeneratedLevel level =
                advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json");
            INFO("loops " << loops << ", seed " << seed);

            REQUIRE(level.rooms.size() == Rooms);
            REQUIRE(doorsBetweenRooms(level) == Rooms - 1 + loops);
        }
    }
}

TEST_CASE("A loop never opens a second door into the exit", "[app][content][generation]")
{
    const RoomPieces catalog = everyDoorCatalog(6, 1);
    const std::string exitPrefix =
        std::format("{}_", static_cast<int>(advanced_platformer::RoomRole::Exit));
    for (std::uint32_t seed = 1; seed <= 50; ++seed)
    {
        const GeneratedLevel level =
            advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json");
        INFO("seed " << seed);

        const auto exit = std::ranges::find_if(
            level.rooms,
            [&](const advanced_platformer::GeneratedRoom& room)
            { return room.piece.starts_with(exitPrefix); });
        REQUIRE(exit != level.rooms.end());
        REQUIRE(std::popcount(doorBitsOf(*exit)) == 1);
    }
}

TEST_CASE("A mirrored piece flips its placements with its map", "[app][content][generation]")
{
    RoomPieces catalog = fixtureCatalog({2, 1}, 2);
    catalog.pieces[3].actors.push_back(
        {.id = "guard",
         .definitionName = "test_guard",
         .spawn = {1, 4},
         .patrol = advanced_platformer::PatrolPlacement{{1, 4}, {6, 4}}});
    const GeneratedLevel level = advanced_platformer::generateLevel(catalog, 1, 1, "pieces.json");

    REQUIRE(level.mapRows[3] == "#.............#");
    REQUIRE(level.playerSpawn == Cell{13, 4});
    REQUIRE(level.actors.size() == 1);
    REQUIRE(level.actors.front().id == "room0_guard");
    REQUIRE(level.actors.front().spawn == Cell{13, 4});
    const advanced_platformer::PatrolPlacement patrol =
        level.actors.front().patrol.value_or(advanced_platformer::PatrolPlacement{});
    REQUIRE(patrol.first == Cell{13, 4});
    REQUIRE(patrol.second == Cell{8, 4});
    REQUIRE(level.exit.spawn == Cell{1, 4});
}

TEST_CASE(
    "A level fails to generate when no piece fits a room's doors",
    "[app][content][generation]")
{
    RoomPieces catalog = fixtureCatalog({5, 1}, 5);
    std::erase_if(
        catalog.pieces,
        [](const advanced_platformer::RoomPiece& piece)
        {
            return piece.role != advanced_platformer::RoomRole::Start &&
                   piece.role != advanced_platformer::RoomRole::Exit;
        });

    REQUIRE_THROWS_WITH(
        advanced_platformer::generateLevel(catalog, 1, 7, "pieces.json"),
        Catch::Matchers::StartsWith("pieces.json: no corridor, shaft or arena piece has doors "));
}

TEST_CASE("A level fails to generate when no loop fits its rooms", "[app][content][generation]")
{
    RoomPieces catalog = fixtureCatalog({9, 1}, 5);
    catalog.run.loops = 1;

    REQUIRE_THROWS_WITH(
        advanced_platformer::generateLevel(catalog, 1, 1, "pieces.json"),
        "Could not grow 5 rooms with a 3-room main route and 1 closed loops in a 9 by 1 grid");
}

TEST_CASE("Each level adds rooms until the run's cap", "[app][content][generation]")
{
    RoomPieces catalog = advanced_platformer::loadRoomPieceCatalog(FixturePieces);
    catalog.run = {
        .grid = {9, 1},
        .firstRooms = 3,
        .roomsPerLevel = 2,
        .maxRooms = 7,
        .mainRoutePercent = 50,
        .sideBranchRooms = 4};
    const auto roomsIn = [&](int levelNumber)
    {
        const GeneratedLevel level =
            advanced_platformer::generateLevel(catalog, levelNumber, 17, "pieces.json");
        return (static_cast<int>(level.mapRows.front().size()) - 1) / 7;
    };

    REQUIRE(roomsIn(1) == 3);
    REQUIRE(roomsIn(2) == 5);
    REQUIRE(roomsIn(3) == 7);
    REQUIRE(roomsIn(4) == 7);
    REQUIRE(roomsIn(1000000) == 7);
    REQUIRE_THROWS_AS(
        advanced_platformer::generateLevel(catalog, 0, 17, "pieces.json"), std::invalid_argument);
}

TEST_CASE("Level seeds follow from the run seed", "[app][content][generation]")
{
    REQUIRE(advanced_platformer::runLevelSeed(5, 1) == advanced_platformer::runLevelSeed(5, 1));
    REQUIRE(advanced_platformer::runLevelSeed(5, 1) != advanced_platformer::runLevelSeed(5, 2));
    REQUIRE(advanced_platformer::runLevelSeed(5, 1) != advanced_platformer::runLevelSeed(6, 1));
    REQUIRE(advanced_platformer::nextRunSeed(5) == advanced_platformer::nextRunSeed(5));
    REQUIRE(advanced_platformer::nextRunSeed(5) != 5);
}

namespace
{
    RoomPieces focusCatalog(const std::string& piece)
    {
        RoomPieces catalog = fixtureCatalog({5, 1}, 5);
        catalog.run.focusPiece = piece;
        return catalog;
    }

    std::vector<std::string> piecesIn(const GeneratedLevel& level)
    {
        std::vector<std::string> pieces;
        pieces.reserve(level.rooms.size());
        for (const advanced_platformer::GeneratedRoom& room : level.rooms)
        {
            pieces.push_back(room.piece);
        }
        return pieces;
    }
}

TEST_CASE(
    "A focus piece's level runs from a start room through the piece to an exit",
    "[app][content][generation]")
{
    const RoomPieces catalog = focusCatalog("hall");
    std::set<int> exitColumns;
    for (std::uint32_t seed = 1; seed <= 10; ++seed)
    {
        const GeneratedLevel level =
            advanced_platformer::generateLevel(catalog, 1, seed, "pieces.json");
        INFO("seed " << seed);

        REQUIRE(piecesIn(level) == std::vector<std::string>{"start_end", "hall", "exit"});
        REQUIRE(level.mapRows.front().size() == 3 * 7 + 1);
        REQUIRE(roomWith(level, "hall").origin == Cell{7, 0});
        exitColumns.insert(roomWith(level, "exit").origin.x);
    }
    REQUIRE(exitColumns == std::set<int>{0, 14});
}

TEST_CASE("Only the focus piece places actors and pickups", "[app][content][generation]")
{
    const GeneratedLevel hall =
        advanced_platformer::generateLevel(focusCatalog("hall"), 1, 3, "pieces.json");
    REQUIRE(hall.actors.size() == 1);
    REQUIRE(hall.actors.front().id == "room1_test_guard_1");
    REQUIRE(hall.pickups.empty());

    const GeneratedLevel start =
        advanced_platformer::generateLevel(focusCatalog("start"), 1, 3, "pieces.json");
    REQUIRE(start.rooms.size() == 3);
    REQUIRE(start.rooms.front().piece == "start");
    REQUIRE(std::ranges::count(piecesIn(start), "store") == 1);
    REQUIRE(start.actors.empty());
    REQUIRE(start.pickups.empty());
    REQUIRE(start.playerSpawn.y == 4);
}

TEST_CASE(
    "A one-door focus piece is entered from a start room that also leads to the exit",
    "[app][content][generation]")
{
    const GeneratedLevel store =
        advanced_platformer::generateLevel(focusCatalog("store"), 1, 1, "pieces.json");
    REQUIRE(piecesIn(store) == std::vector<std::string>{"start", "store", "exit"});
    REQUIRE(roomWith(store, "store").origin == Cell{14, 0});
    REQUIRE(roomWith(store, "start").origin == Cell{7, 0});
    REQUIRE(roomWith(store, "exit").origin == Cell{0, 0});
    REQUIRE(store.pickups.size() == 1);

    const GeneratedLevel exit =
        advanced_platformer::generateLevel(focusCatalog("exit"), 1, 1, "pieces.json");
    REQUIRE(piecesIn(exit) == std::vector<std::string>{"start_end", "exit"});
    REQUIRE(exit.exit.definitionName == "test_door");
}

TEST_CASE(
    "A focus level fails to generate when no pieces can lead into the piece",
    "[app][content][generation]")
{
    RoomPieces catalog = focusCatalog("hall");
    std::erase_if(
        catalog.pieces,
        [](const advanced_platformer::RoomPiece& piece) { return piece.name == "start_end"; });

    REQUIRE_THROWS_WITH(
        advanced_platformer::generateLevel(catalog, 1, 1, "pieces.json"),
        "pieces.json: no pieces can lead into hall through its doors and on to an exit");
    catalog.run.focusPiece = "nowhere";
    REQUIRE_THROWS_WITH(
        advanced_platformer::generateLevel(catalog, 1, 1, "pieces.json"),
        "pieces.json: no piece is named nowhere");
}
