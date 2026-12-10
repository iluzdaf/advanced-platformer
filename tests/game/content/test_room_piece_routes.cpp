#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iterator>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>

#include "content/actor_catalog.hpp"
#include "content/actor_definition.hpp"
#include "content/game_catalogs.hpp"
#include "content/item_catalog.hpp"
#include "content/pickup_catalog.hpp"
#include "content/tile_catalog.hpp"
#include "level/level_composition.hpp"
#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/level/placements.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/level/room_pieces.hpp"
#include "content/room_pieces.hpp"
#include "advanced_platformer/level/level_generator.hpp"
#include "advanced_platformer/math/coordinates.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/physics/segment_cast.hpp"
#include "advanced_platformer/movement/surface_climb.hpp"
#include "advanced_platformer/navigation/actor_navigation.hpp"
#include "advanced_platformer/navigation/navigation_fill.hpp"
#include "advanced_platformer/navigation/navigation_path.hpp"
#include "advanced_platformer/navigation/platformer_connection_cache.hpp"
#include "advanced_platformer/navigation/platformer_traversal_profile.hpp"
#include "advanced_platformer/navigation/route.hpp"
#include "advanced_platformer/world/level_validation.hpp"
#include "advanced_platformer/world/pickup.hpp"
#include "advanced_platformer/world/sight.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "advanced_platformer/world/world.hpp"
#include "support/fixed_step.hpp"
#include "support/player_reach.hpp"

namespace
{
    using advanced_platformer::Cell;
    using advanced_platformer::GeneratedLevel;
    using advanced_platformer::RoomDoors;
    using advanced_platformer::RoomPiece;
    using advanced_platformer::RoomPieces;
    using advanced_platformer::RoomRole;
    using advanced_platformer::RoomSide;
    constexpr std::array AllSides{RoomSide::Left, RoomSide::Right, RoomSide::Up, RoomSide::Down};
    constexpr advanced_platformer::GridSize Grid{5, 5};
    constexpr Cell Centre{2, 2};
    constexpr std::uint32_t SeedsToTry = 50000;

    struct Orientation
    {
        RoomPiece piece;
        bool mirrored = false;
    };

    RoomDoors doorsOf(const Orientation& orientation)
    {
        const RoomDoors doors = orientation.piece.doors;
        return orientation.mirrored ? mirroredDoors(doors) : doors;
    }

    std::string describe(const Orientation& orientation)
    {
        return orientation.piece.name + (orientation.mirrored ? " (mirrored)" : "");
    }

    bool mirrorsToItself(const RoomPiece& piece)
    {
        return std::ranges::all_of(
            piece.rows,
            [](const std::string& row)
            { return std::ranges::equal(row, row | std::views::reverse); });
    }

    std::vector<Orientation> orientations(const RoomPieces& catalog, RoomRole role)
    {
        std::vector<Orientation> result;
        for (const RoomPiece& piece : catalog.pieces)
        {
            if (piece.role != role)
            {
                continue;
            }
            result.push_back({piece, false});
            if (piece.mirror && !mirrorsToItself(piece))
            {
                result.push_back({piece, true});
            }
        }
        return result;
    }

    bool isMirroredAt(const GeneratedLevel& level, const RoomPiece& piece, Cell origin)
    {
        for (std::size_t row = 0; row < piece.rows.size(); ++row)
        {
            const std::string placed =
                level.mapRows[static_cast<std::size_t>(origin.y) + row].substr(
                    static_cast<std::size_t>(origin.x), piece.rows[row].size());
            if (placed != piece.rows[row])
            {
                return true;
            }
        }
        return false;
    }

    struct Route
    {
        std::string name;
        RoomPieces catalog;
        std::vector<Cell> slots;
        Orientation tested;
        Cell testedSlot;
        Cell exitSlot;
        std::vector<std::pair<Cell, std::string>> pinnedRooms;
    };

    Cell originOf(const RoomPieces& catalog, const Route& route, Cell room)
    {
        Cell least = route.slots.front();
        for (const Cell slot : route.slots)
        {
            least = {std::min(least.x, slot.x), std::min(least.y, slot.y)};
        }
        return {
            (room.x - least.x) * (catalog.roomSize.width - 1),
            (room.y - least.y) * (catalog.roomSize.height - 1)};
    }

    bool pieceAt(
        const GeneratedLevel& level,
        const Route& route,
        Cell slot,
        const std::string& name)
    {
        const Cell origin = originOf(route.catalog, route, slot);
        return std::ranges::any_of(
            level.rooms,
            [&](const advanced_platformer::GeneratedRoom& room)
            { return room.origin == origin && room.piece == name; });
    }

    bool roomAt(const GeneratedLevel& level, const Route& route, Cell slot, RoomRole role)
    {
        const Cell origin = originOf(route.catalog, route, slot);
        return std::ranges::any_of(
            level.rooms,
            [&](const advanced_platformer::GeneratedRoom& room)
            {
                return room.origin == origin &&
                       std::ranges::any_of(
                           route.catalog.pieces,
                           [&](const RoomPiece& piece)
                           { return piece.name == room.piece && piece.role == role; });
            });
    }

    std::optional<GeneratedLevel> generateRoute(Route route)
    {
        const int rooms = static_cast<int>(route.slots.size());
        const int routeRooms =
            std::abs(route.exitSlot.x - Centre.x) + std::abs(route.exitSlot.y - Centre.y) + 1;
        route.catalog.run = {
            .grid = Grid,
            .firstRooms = rooms,
            .roomsPerLevel = 0,
            .maxRooms = rooms,
            .mainRoutePercent = routeRooms * 100 / rooms,
            .sideBranchRooms = 1};
        for (std::uint32_t seed = 1; seed <= SeedsToTry; ++seed)
        {
            GeneratedLevel level;
            try
            {
                level = advanced_platformer::generateLevel(route.catalog, 1, seed, "route");
            }
            catch (const std::invalid_argument&)
            {
                continue;
            }
            if (roomAt(level, route, route.slots.front(), RoomRole::Start) &&
                roomAt(level, route, route.exitSlot, RoomRole::Exit) &&
                std::ranges::all_of(
                    route.pinnedRooms,
                    [&](const auto& pinned)
                    { return pieceAt(level, route, pinned.first, pinned.second); }) &&
                isMirroredAt(
                    level, route.tested.piece, originOf(route.catalog, route, route.testedSlot)) ==
                    route.tested.mirrored)
            {
                return level;
            }
        }
        return std::nullopt;
    }

    bool routeWorks(const Route& route)
    {
        static const advanced_platformer::GameCatalogs shippedCatalogs =
            advanced_platformer::loadGameCatalogs("assets/catalogs");
        const std::optional<GeneratedLevel> level = generateRoute(route);
        if (!level.has_value())
        {
            FAIL("No seed laid the route out");
            return false;
        }
        return tests::playerReachesExit(*level, shippedCatalogs);
    }

    void addPiecesWithOnlyDoor(
        RoomPieces& catalog,
        const RoomPieces& shipped,
        RoomRole role,
        RoomSide side)
    {
        for (const RoomPiece& piece : shipped.pieces)
        {
            if (piece.role == role &&
                (piece.doors == withDoor(RoomDoors{}, side) ||
                 (piece.mirror && mirroredDoors(piece.doors) == withDoor(RoomDoors{}, side))))
            {
                catalog.pieces.push_back(piece);
            }
        }
    }

    void addFillersWithOnlyDoor(RoomPieces& catalog, const RoomPieces& shipped, RoomSide side)
    {
        for (const RoomRole role : {RoomRole::Corridor, RoomRole::Shaft, RoomRole::Arena})
        {
            addPiecesWithOnlyDoor(catalog, shipped, role, side);
        }
    }

    RoomPieces emptyCatalog(const RoomPieces& shipped)
    {
        return {
            .roomSize = shipped.roomSize,
            .run = shipped.run,
            .tileLegend = shipped.tileLegend,
            .open = shipped.open};
    }

    std::vector<Route> doorPairRoutes(const RoomPieces& shipped)
    {
        std::vector<Route> routes;
        for (const RoomRole role : {RoomRole::Corridor, RoomRole::Shaft, RoomRole::Arena})
        {
            for (const Orientation& piece : orientations(shipped, role))
            {
                const RoomDoors doors = doorsOf(piece);
                for (const RoomSide from : AllSides)
                {
                    for (const RoomSide to : AllSides)
                    {
                        if (from == to || !hasDoor(doors, from) || !hasDoor(doors, to))
                        {
                            continue;
                        }
                        const RoomSide towardsPiece = advanced_platformer::oppositeOf(from);
                        const Cell pieceSlot =
                            advanced_platformer::stepTowards(Centre, towardsPiece);
                        Route route{
                            .name = describe(piece) + " from " +
                                    std::string(advanced_platformer::nameOf(from)) + " to " +
                                    std::string(advanced_platformer::nameOf(to)),
                            .catalog = emptyCatalog(shipped),
                            .slots = {Centre, pieceSlot},
                            .tested = piece,
                            .testedSlot = pieceSlot};
                        addPiecesWithOnlyDoor(
                            route.catalog, shipped, RoomRole::Start, towardsPiece);
                        route.catalog.pieces.push_back(piece.piece);
                        for (const RoomSide door : AllSides)
                        {
                            if (door == from || !hasDoor(doors, door))
                            {
                                continue;
                            }
                            route.slots.push_back(
                                advanced_platformer::stepTowards(pieceSlot, door));
                            const RoomSide facing = advanced_platformer::oppositeOf(door);
                            if (door == to)
                            {
                                route.exitSlot = route.slots.back();
                                addPiecesWithOnlyDoor(
                                    route.catalog, shipped, RoomRole::Exit, facing);
                            }
                            else
                            {
                                addFillersWithOnlyDoor(route.catalog, shipped, facing);
                            }
                        }
                        routes.push_back(std::move(route));
                    }
                }
            }
        }
        return routes;
    }

    std::vector<Route> startRoutes(const RoomPieces& shipped)
    {
        std::vector<Route> routes;
        for (const Orientation& piece : orientations(shipped, RoomRole::Start))
        {
            const RoomDoors doors = doorsOf(piece);
            for (const RoomSide side : AllSides)
            {
                if (!hasDoor(doors, side))
                {
                    continue;
                }
                Route route{
                    .name = describe(piece) + " through " +
                            std::string(advanced_platformer::nameOf(side)),
                    .catalog = emptyCatalog(shipped),
                    .slots = {Centre},
                    .tested = piece,
                    .testedSlot = Centre};
                route.catalog.pieces.push_back(piece.piece);
                for (const RoomSide door : AllSides)
                {
                    if (!hasDoor(doors, door))
                    {
                        continue;
                    }
                    route.slots.push_back(advanced_platformer::stepTowards(Centre, door));
                    const RoomSide facing = advanced_platformer::oppositeOf(door);
                    if (door == side)
                    {
                        route.exitSlot = route.slots.back();
                        addPiecesWithOnlyDoor(route.catalog, shipped, RoomRole::Exit, facing);
                    }
                    else
                    {
                        addFillersWithOnlyDoor(route.catalog, shipped, facing);
                    }
                }
                routes.push_back(std::move(route));
            }
        }
        return routes;
    }

    std::vector<Route> exitRoutes(const RoomPieces& shipped)
    {
        std::vector<Route> routes;
        for (const Orientation& piece : orientations(shipped, RoomRole::Exit))
        {
            const RoomDoors doors = doorsOf(piece);
            for (const RoomSide side : AllSides)
            {
                if (!hasDoor(doors, side))
                {
                    continue;
                }
                const RoomSide towardsExit = advanced_platformer::oppositeOf(side);
                const Cell exitSlot = advanced_platformer::stepTowards(Centre, towardsExit);
                Route route{
                    .name = describe(piece) + " through " +
                            std::string(advanced_platformer::nameOf(side)),
                    .catalog = emptyCatalog(shipped),
                    .slots = {Centre, exitSlot},
                    .tested = piece,
                    .testedSlot = exitSlot,
                    .exitSlot = exitSlot};
                addPiecesWithOnlyDoor(route.catalog, shipped, RoomRole::Start, towardsExit);
                route.catalog.pieces.push_back(piece.piece);
                routes.push_back(std::move(route));
            }
        }
        return routes;
    }

    RoomPieces shippedPieces()
    {
        return advanced_platformer::loadRoomPieceCatalog("assets/catalogs/pieces.json");
    }
}

TEST_CASE("Every shipped room piece joins each pair of its doors", "[app][content][generation]")
{
    for (const Route& route : doorPairRoutes(shippedPieces()))
    {
        INFO(route.name);
        CHECK(routeWorks(route));
    }
}

TEST_CASE(
    "Every shipped start room reaches an exit through each of its doors",
    "[app][content][generation]")
{
    for (const Route& route : startRoutes(shippedPieces()))
    {
        INFO(route.name);
        CHECK(routeWorks(route));
    }
}

namespace
{
    struct ReturnRoute
    {
        Route route;
        Cell leftSlot;
        RoomSide leftThrough = RoomSide::Left;
    };

    std::vector<ReturnRoute> startReturnRoutes(const RoomPieces& shipped)
    {
        std::vector<ReturnRoute> routes;
        for (const Route& route : startRoutes(shipped))
        {
            const RoomDoors doors = doorsOf(route.tested);
            for (const RoomSide side : AllSides)
            {
                const Cell slot = advanced_platformer::stepTowards(Centre, side);
                if (!hasDoor(doors, side) || slot == route.exitSlot)
                {
                    continue;
                }
                RoomPieces fillers = emptyCatalog(shipped);
                addFillersWithOnlyDoor(fillers, shipped, advanced_platformer::oppositeOf(side));
                for (const RoomPiece& filler : fillers.pieces)
                {
                    ReturnRoute returning{.route = route, .leftSlot = slot, .leftThrough = side};
                    returning.route.pinnedRooms = {{slot, filler.name}};
                    RoomPieces& catalog = returning.route.catalog;
                    catalog = emptyCatalog(shipped);
                    catalog.pieces.push_back(route.tested.piece);
                    for (const RoomSide door : AllSides)
                    {
                        const Cell next = advanced_platformer::stepTowards(Centre, door);
                        const RoomSide facing = advanced_platformer::oppositeOf(door);
                        if (!hasDoor(doors, door) || door == side)
                        {
                            continue;
                        }
                        if (next == route.exitSlot)
                        {
                            addPiecesWithOnlyDoor(catalog, shipped, RoomRole::Exit, facing);
                        }
                        else
                        {
                            addFillersWithOnlyDoor(catalog, shipped, facing);
                        }
                    }
                    if (std::ranges::none_of(
                            catalog.pieces,
                            [&](const RoomPiece& piece) { return piece.name == filler.name; }))
                    {
                        catalog.pieces.push_back(filler);
                    }
                    returning.route.name = route.name + " after leaving through " +
                                           std::string(advanced_platformer::nameOf(side)) +
                                           " into " + filler.name;
                    routes.push_back(std::move(returning));
                }
            }
        }
        return routes;
    }

    bool standable(const advanced_platformer::TileMap& map, Cell cell)
    {
        return !map.blocksMovement(cell) && !map.blocksMovement({cell.x, cell.y - 1}) &&
               map.blocksMovement({cell.x, cell.y + 1});
    }

    Cell doorway(
        const advanced_platformer::TileMap& map,
        const RoomPieces& catalog,
        const ReturnRoute& returning)
    {
        const Cell origin = originOf(catalog, returning.route, Centre);
        const int width = catalog.roomSize.width - 1;
        const int height = catalog.roomSize.height - 1;
        const bool sideways =
            returning.leftThrough == RoomSide::Left || returning.leftThrough == RoomSide::Right;
        const Cell first =
            returning.leftThrough == RoomSide::Right  ? Cell{origin.x + width, origin.y}
            : returning.leftThrough == RoomSide::Down ? Cell{origin.x, origin.y + height}
                                                      : origin;
        std::vector<Cell> open;
        for (int step = 0; step <= (sideways ? height : width); ++step)
        {
            const Cell cell =
                sideways ? Cell{first.x, first.y + step} : Cell{first.x + step, first.y};
            if (!map.blocksMovement(cell))
            {
                open.push_back(cell);
            }
        }
        if (sideways)
        {
            return open.back();
        }
        return open[open.size() / 2];
    }

    std::optional<Cell> firstLandingOutside(
        const GeneratedLevel& level,
        const ReturnRoute& returning,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        const RoomPieces& catalog = returning.route.catalog;
        const advanced_platformer::TileMap map =
            advanced_platformer::composeTileMap(level.mapRows, level.tileLegend, catalogs.tiles);
        const Cell origin = originOf(catalog, returning.route, returning.leftSlot);
        const Cell door = doorway(map, catalog, returning);
        std::vector<Cell> cells;
        for (int y = origin.y + 1; y < origin.y + catalog.roomSize.height - 1; ++y)
        {
            for (int x = origin.x + 1; x < origin.x + catalog.roomSize.width - 1; ++x)
            {
                if (standable(map, {x, y}))
                {
                    cells.push_back({x, y});
                }
            }
        }
        std::ranges::sort(
            cells,
            {},
            [&](Cell cell)
            {
                const int dx = cell.x - door.x;
                const int dy = cell.y - door.y;
                return dx * dx + dy * dy;
            });
        advanced_platformer::Actor player = advanced_platformer::composePlayer(catalogs, 0);
        advanced_platformer::moveFeetTo(
            player.body.bounds, advanced_platformer::feetInCell(map.tileSize(), level.playerSpawn));
        for (const Cell cell : cells)
        {
            if (advanced_platformer::actorCanReach(
                    map,
                    player,
                    advanced_platformer::feetInCell(map.tileSize(), cell),
                    tests::FixedStepSeconds))
            {
                return cell;
            }
        }
        return std::nullopt;
    }
}

TEST_CASE(
    "Every shipped start room lets the player back in through each door they leave by",
    "[app][content][generation]")
{
    const advanced_platformer::GameCatalogs catalogs =
        advanced_platformer::loadGameCatalogs("assets/catalogs");
    for (const ReturnRoute& returning : startReturnRoutes(shippedPieces()))
    {
        INFO(returning.route.name);
        const std::optional<GeneratedLevel> level = generateRoute(returning.route);
        CHECK(level.has_value());
        if (!level.has_value())
        {
            continue;
        }
        const std::optional<Cell> landing = firstLandingOutside(*level, returning, catalogs);
        CHECK(landing.has_value());
        if (!landing.has_value())
        {
            continue;
        }
        GeneratedLevel outside = *level;
        outside.playerSpawn = *landing;
        CHECK(tests::playerReachesExit(outside, catalogs));
    }
}

TEST_CASE("Every shipped exit room is reached through its door", "[app][content][generation]")
{
    for (const Route& route : exitRoutes(shippedPieces()))
    {
        INFO(route.name);
        CHECK(routeWorks(route));
    }
}

namespace
{
    constexpr float SettleSeconds = 10.0F;

    glm::vec2 feetOnceTileBelowBreaks(
        const advanced_platformer::TileMap& map,
        const advanced_platformer::Pickup& pickup,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        const glm::vec2 feet = advanced_platformer::feetOf(pickup.body.bounds);
        const Cell cell = advanced_platformer::cellAtFeet(map.tileSize(), feet);
        advanced_platformer::TileMap broken = map;
        if (!broken.breakTile({cell.x, cell.y + 1}))
        {
            return feet;
        }
        advanced_platformer::World world(advanced_platformer::composeItems(catalogs.items, 0));
        world.addPickup(pickup);
        const advanced_platformer::Aabb& bounds = world.pickups().front().body.bounds;
        const int steps = static_cast<int>(SettleSeconds / tests::FixedStepSeconds);
        for (int count = 0; count < steps; ++count)
        {
            const glm::vec2 before = advanced_platformer::feetOf(bounds);
            advanced_platformer::updatePickupMovement(broken, world, tests::FixedStepSeconds);
            if (advanced_platformer::feetOf(bounds) == before)
            {
                break;
            }
        }
        return advanced_platformer::feetOf(bounds);
    }

    bool playerReachesPickup(
        const GeneratedLevel& level,
        const advanced_platformer::PickupPlacement& placement,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        const advanced_platformer::TileMap map =
            advanced_platformer::composeTileMap(level.mapRows, level.tileLegend, catalogs.tiles);
        advanced_platformer::Actor player = advanced_platformer::composePlayer(catalogs, 0);
        advanced_platformer::moveFeetTo(
            player.body.bounds, advanced_platformer::feetInCell(map.tileSize(), level.playerSpawn));
        const advanced_platformer::Pickup pickup = advanced_platformer::composePickup(
            advanced_platformer::pickupDefinition(catalogs.pickups, placement.definitionName),
            catalogs.items,
            0,
            advanced_platformer::feetInCell(map.tileSize(), placement.spawn));
        return advanced_platformer::actorCanReach(
                   map,
                   player,
                   advanced_platformer::feetOf(pickup.body.bounds),
                   tests::FixedStepSeconds) ||
               advanced_platformer::actorCanReach(
                   map,
                   player,
                   feetOnceTileBelowBreaks(map, pickup, catalogs),
                   tests::FixedStepSeconds);
    }
}

TEST_CASE(
    "Every shipped pickup is within the player's reach in each route level",
    "[app][content][generation]")
{
    const advanced_platformer::GameCatalogs catalogs =
        advanced_platformer::loadGameCatalogs("assets/catalogs");
    const RoomPieces shipped = shippedPieces();
    std::vector<Route> routes = doorPairRoutes(shipped);
    std::ranges::move(startRoutes(shipped), std::back_inserter(routes));
    std::ranges::move(exitRoutes(shipped), std::back_inserter(routes));
    for (const Route& route : routes)
    {
        const std::optional<GeneratedLevel> level = generateRoute(route);
        if (!level.has_value())
        {
            continue;
        }
        for (const advanced_platformer::PickupPlacement& pickup : level->pickups)
        {
            INFO(route.name << ": " << pickup.id);
            CHECK(playerReachesPickup(*level, pickup, catalogs));
        }
    }
}

namespace
{
    using advanced_platformer::RouteLocation;

    struct RouteLocationHash
    {
        std::size_t operator()(const RouteLocation& location) const
        {
            return advanced_platformer::CellHash{}(location.cell) * 5 +
                   static_cast<std::size_t>(location.surface);
        }
    };

    using Locations = std::unordered_set<RouteLocation, RouteLocationHash>;
    using Leaving =
        std::unordered_map<RouteLocation, std::vector<RouteLocation>, RouteLocationHash>;

    struct PlayerMoves
    {
        Leaving forward;
        Leaving backward;
    };

    PlayerMoves playerMoves(
        const advanced_platformer::TileMap& map,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        const advanced_platformer::PlatformerTraversalProfile profile =
            advanced_platformer::platformerTraversalProfileFor(
                advanced_platformer::composePlayer(catalogs, 0), tests::FixedStepSeconds);
        advanced_platformer::PlatformerConnectionCache cache;
        for (int y = 0; y < map.height(); ++y)
        {
            for (int x = 0; x < map.width(); ++x)
            {
                cache.queue({x, y}, profile);
            }
        }
        while (cache.cellsPending(profile) > 0)
        {
            advanced_platformer::advanceNavigationFill(
                map, cache, advanced_platformer::NavigationFillTicksPerStep);
        }
        PlayerMoves moves;
        for (int y = 0; y < map.height(); ++y)
        {
            for (int x = 0; x < map.width(); ++x)
            {
                const std::vector<advanced_platformer::RouteConnection>* connections =
                    cache.cachedConnections({x, y}, profile);
                if (connections == nullptr)
                {
                    continue;
                }
                for (const advanced_platformer::RouteConnection& connection : *connections)
                {
                    const RouteLocation from{{x, y}, connection.sourceSurface};
                    moves.forward[from].push_back(connection.step.destination);
                    moves.backward[connection.step.destination].push_back(from);
                }
            }
        }
        return moves;
    }

    Locations reachableFrom(const Leaving& leaving, const std::vector<RouteLocation>& starts)
    {
        Locations reached(starts.begin(), starts.end());
        std::deque<RouteLocation> waiting(starts.begin(), starts.end());
        while (!waiting.empty())
        {
            const RouteLocation location = waiting.front();
            waiting.pop_front();
            const auto next = leaving.find(location);
            if (next == leaving.end())
            {
                continue;
            }
            for (const RouteLocation& destination : next->second)
            {
                if (reached.insert(destination).second)
                {
                    waiting.push_back(destination);
                }
            }
        }
        return reached;
    }

    std::string spotIn(const GeneratedLevel& level, const RoomPieces& catalog, Cell cell)
    {
        for (const advanced_platformer::GeneratedRoom& room : level.rooms)
        {
            const Cell local{cell.x - room.origin.x, cell.y - room.origin.y};
            if (local.x >= 0 && local.x < catalog.roomSize.width && local.y >= 0 &&
                local.y < catalog.roomSize.height)
            {
                return room.piece + " cell " + std::to_string(local.x) + "," +
                       std::to_string(local.y);
            }
        }
        return "a cell outside every room";
    }

    std::vector<std::string> trappedSpots(
        const GeneratedLevel& level,
        const RoomPieces& catalog,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        const advanced_platformer::TileMap map =
            advanced_platformer::composeTileMap(level.mapRows, level.tileLegend, catalogs.tiles);
        const PlayerMoves moves = playerMoves(map, catalogs);
        const Locations reached = reachableFrom(moves.forward, {{level.playerSpawn}});
        std::vector<RouteLocation> atExit;
        for (const RouteLocation& location : reached)
        {
            if (location.cell == level.exit.spawn)
            {
                atExit.push_back(location);
            }
        }
        const Locations leadOut = reachableFrom(moves.backward, atExit);
        std::vector<std::string> trapped;
        for (const RouteLocation& location : reached)
        {
            if (!leadOut.contains(location))
            {
                trapped.push_back(spotIn(level, catalog, location.cell));
            }
        }
        std::ranges::sort(trapped);
        return trapped;
    }
}

TEST_CASE(
    "Every spot the player can reach in a route level still leads to its exit",
    "[app][content][generation]")
{
    const advanced_platformer::GameCatalogs catalogs =
        advanced_platformer::loadGameCatalogs("assets/catalogs");
    const RoomPieces shipped = shippedPieces();
    std::vector<Route> routes = doorPairRoutes(shipped);
    std::ranges::move(startRoutes(shipped), std::back_inserter(routes));
    std::ranges::move(exitRoutes(shipped), std::back_inserter(routes));
    for (ReturnRoute& returning : startReturnRoutes(shipped))
    {
        routes.push_back(std::move(returning.route));
    }
    for (const Route& route : routes)
    {
        const std::optional<GeneratedLevel> level = generateRoute(route);
        if (!level.has_value())
        {
            continue;
        }
        const std::vector<std::string> trapped = trappedSpots(*level, route.catalog, catalogs);
        for (const std::string& spot : trapped)
        {
            UNSCOPED_INFO(route.name << ": the player is trapped in " << spot);
        }
        CHECK(trapped.empty());
    }
}

namespace
{
    using CellSet = std::unordered_set<Cell, advanced_platformer::CellHash>;
    using PieceCells = std::unordered_map<std::string, CellSet>;

    advanced_platformer::TileMap pieceMap(
        const RoomPiece& piece,
        const RoomPieces& catalog,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        return advanced_platformer::composeTileMap(piece.rows, catalog.tileLegend, catalogs.tiles);
    }

    bool insideRoom(const RoomPieces& catalog, Cell local)
    {
        return local.x >= 1 && local.x < catalog.roomSize.width - 1 && local.y >= 1 &&
               local.y < catalog.roomSize.height - 1;
    }

    bool placedMirrored(
        const GeneratedLevel& level,
        const RoomPieces& catalog,
        const RoomPiece& piece,
        Cell origin)
    {
        for (int y = 1; y < catalog.roomSize.height - 1; ++y)
        {
            for (int x = 1; x < catalog.roomSize.width - 1; ++x)
            {
                const int mapY = origin.y + y;
                const int mapX = origin.x + x;
                if (level.mapRows[static_cast<std::size_t>(mapY)][static_cast<std::size_t>(mapX)] !=
                    piece.rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)])
                {
                    return true;
                }
            }
        }
        return false;
    }

    void recordReachedLedges(
        const GeneratedLevel& level,
        const RoomPieces& catalog,
        const Locations& reached,
        PieceCells& ledges)
    {
        for (const RouteLocation& location : reached)
        {
            for (const advanced_platformer::GeneratedRoom& room : level.rooms)
            {
                Cell local{location.cell.x - room.origin.x, location.cell.y - room.origin.y};
                if (!insideRoom(catalog, local))
                {
                    continue;
                }
                const auto piece = std::ranges::find(catalog.pieces, room.piece, &RoomPiece::name);
                if (piece != catalog.pieces.end() &&
                    placedMirrored(level, catalog, *piece, room.origin))
                {
                    local.x = catalog.roomSize.width - 1 - local.x;
                }
                ledges[room.piece].insert(local);
            }
        }
    }

    void collectReachedLedges(
        const GeneratedLevel& level,
        const RoomPieces& catalog,
        const advanced_platformer::GameCatalogs& catalogs,
        PieceCells& ledges)
    {
        const advanced_platformer::TileMap map =
            advanced_platformer::composeTileMap(level.mapRows, level.tileLegend, catalogs.tiles);
        advanced_platformer::TileMap broken = map;
        for (int y = 0; y < map.height(); ++y)
        {
            for (int x = 0; x < map.width(); ++x)
            {
                broken.breakTile({x, y});
            }
        }
        for (const advanced_platformer::TileMap* each :
             std::array<const advanced_platformer::TileMap*, 2>{&map, &broken})
        {
            const PlayerMoves moves = playerMoves(*each, catalogs);
            recordReachedLedges(
                level, catalog, reachableFrom(moves.forward, {{level.playerSpawn}}), ledges);
        }
    }

    CellSet perchesOf(const RoomPiece& piece, const advanced_platformer::TileMap& map)
    {
        CellSet perches;
        for (const advanced_platformer::ActorPlacement& actor : piece.actors)
        {
            for (const int step : {-1, 1})
            {
                for (Cell cell = actor.spawn; standable(map, cell); cell.x += step)
                {
                    perches.insert(cell);
                }
            }
        }
        return perches;
    }

    std::vector<std::string> ledgesNoOneReaches(
        const RoomPieces& shipped,
        const PieceCells& reached,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        std::vector<std::string> stray;
        for (const RoomPiece& piece : shipped.pieces)
        {
            const advanced_platformer::TileMap map = pieceMap(piece, shipped, catalogs);
            const auto found = reached.find(piece.name);
            const CellSet perches = perchesOf(piece, map);
            for (int y = 1; y < shipped.roomSize.height - 1; ++y)
            {
                for (int x = 1; x < shipped.roomSize.width - 1; ++x)
                {
                    const Cell cell{x, y};
                    if (standable(map, cell) && !map.hurtsAt(cell) && !perches.contains(cell) &&
                        (found == reached.end() || !found->second.contains(cell)))
                    {
                        stray.push_back(
                            piece.name + " cell " + std::to_string(x) + "," + std::to_string(y));
                    }
                }
            }
        }
        return stray;
    }
}

TEST_CASE(
    "Every ledge in a shipped room piece is one the player can reach",
    "[app][content][generation]")
{
    const advanced_platformer::GameCatalogs catalogs =
        advanced_platformer::loadGameCatalogs("assets/catalogs");
    const RoomPieces shipped = shippedPieces();
    std::vector<Route> routes = doorPairRoutes(shipped);
    std::ranges::move(startRoutes(shipped), std::back_inserter(routes));
    std::ranges::move(exitRoutes(shipped), std::back_inserter(routes));
    for (ReturnRoute& returning : startReturnRoutes(shipped))
    {
        routes.push_back(std::move(returning.route));
    }
    PieceCells reached;
    for (const Route& route : routes)
    {
        const std::optional<GeneratedLevel> level = generateRoute(route);
        if (level.has_value())
        {
            collectReachedLedges(*level, route.catalog, catalogs, reached);
        }
    }
    const std::vector<std::string> stray = ledgesNoOneReaches(shipped, reached, catalogs);
    for (const std::string& ledge : stray)
    {
        UNSCOPED_INFO("no route reaches " << ledge);
    }
    CHECK(stray.empty());
}

namespace
{
    CellSet heldCells(const RoomPiece& piece)
    {
        CellSet held;
        for (const advanced_platformer::ActorPlacement& actor : piece.actors)
        {
            held.insert(actor.spawn);
        }
        for (const advanced_platformer::PickupPlacement& pickup : piece.pickups)
        {
            held.insert(pickup.spawn);
        }
        return held;
    }

    std::vector<std::string> ledgesUnderLowCeilings(
        const RoomPieces& shipped,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        std::vector<std::string> low;
        for (const RoomPiece& piece : shipped.pieces)
        {
            const advanced_platformer::TileMap map = pieceMap(piece, shipped, catalogs);
            const CellSet held = heldCells(piece);
            for (int y = 1; y < shipped.roomSize.height - 1; ++y)
            {
                for (int x = 1; x < shipped.roomSize.width - 1; ++x)
                {
                    if (!map.blocksMovement({x, y}) && map.blocksMovement({x, y + 1}) &&
                        map.blocksMovement({x, y - 1}) && !held.contains({x, y}))
                    {
                        low.push_back(
                            piece.name + " cell " + std::to_string(x) + "," + std::to_string(y));
                    }
                }
            }
        }
        return low;
    }
}

TEST_CASE(
    "Every ledge in a shipped room piece has room for the player to stand",
    "[app][content][generation]")
{
    const advanced_platformer::GameCatalogs catalogs =
        advanced_platformer::loadGameCatalogs("assets/catalogs");
    const std::vector<std::string> low = ledgesUnderLowCeilings(shippedPieces(), catalogs);
    for (const std::string& ledge : low)
    {
        UNSCOPED_INFO("no room to stand at " << ledge);
    }
    CHECK(low.empty());
}

namespace
{
    advanced_platformer::Actor placedNpc(
        const advanced_platformer::TileMap& map,
        const advanced_platformer::ActorPlacement& placement,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        advanced_platformer::Actor npc = advanced_platformer::composeActor(
            advanced_platformer::actorDefinition(catalogs.actors, placement.definitionName),
            catalogs.animations,
            0,
            advanced_platformer::feetInCell(map.tileSize(), placement.spawn),
            std::nullopt,
            catalogs.machines);
        if (npc.surfaceClimb.has_value())
        {
            advanced_platformer::gripNearbySurface(map, npc.body.bounds, *npc.surfaceClimb);
        }
        return npc;
    }

    std::vector<Cell> standingCells(const Locations& reached, Cell nearest)
    {
        std::vector<Cell> cells;
        for (const RouteLocation& location : reached)
        {
            if (std::ranges::find(cells, location.cell) == cells.end())
            {
                cells.push_back(location.cell);
            }
        }
        std::ranges::sort(
            cells,
            {},
            [&](Cell cell) { return std::abs(cell.x - nearest.x) + std::abs(cell.y - nearest.y); });
        return cells;
    }

    bool npcReachesPlayer(
        const advanced_platformer::TileMap& map,
        const advanced_platformer::Actor& npc,
        const std::vector<Cell>& playerCells)
    {
        advanced_platformer::PlatformerConnectionCache cache;
        return std::ranges::any_of(
            playerCells,
            [&](Cell cell)
            {
                const glm::vec2 goal = advanced_platformer::feetInCell(map.tileSize(), cell);
                std::optional<advanced_platformer::NavigationPathResult> result =
                    advanced_platformer::findActorPath(
                        map, npc, goal, tests::FixedStepSeconds, cache);
                while (result.has_value() &&
                       result->status == advanced_platformer::NavigationPathStatus::Deferred)
                {
                    advanced_platformer::advanceNavigationFill(map, cache, 1);
                    result = advanced_platformer::findActorPath(
                        map, npc, goal, tests::FixedStepSeconds, cache);
                }
                return result.has_value() &&
                       result->status == advanced_platformer::NavigationPathStatus::Found;
            });
    }

    bool shotReaches(
        advanced_platformer::TileMap map,
        const advanced_platformer::RangedWeapon& gun,
        glm::vec2 from,
        glm::vec2 to)
    {
        const glm::vec2 offset = to - from;
        if (std::hypot(offset.x, offset.y) > gun.projectileSpeed * gun.projectileLifetime)
        {
            return false;
        }
        while (const std::optional<advanced_platformer::TileSegmentHit> hit =
                   advanced_platformer::segmentCastMovementBlockingTiles(
                       map, from, to, gun.projectileSize))
        {
            if (!gun.breaksTiles || !map.breakTile(hit->cell))
            {
                return false;
            }
        }
        return true;
    }

    bool playerShootsNpc(
        const advanced_platformer::TileMap& map,
        const advanced_platformer::Actor& player,
        const advanced_platformer::Actor& npc,
        const std::vector<Cell>& playerCells,
        const advanced_platformer::ItemCatalog& items)
    {
        const glm::vec2 target = advanced_platformer::centerOf(npc.body.bounds);
        const float halfHeight = player.body.bounds.size.y / 2.0F;
        return std::ranges::any_of(
            items.definitions,
            [&](const auto& item)
            {
                const std::optional<advanced_platformer::RangedWeapon>& gun = item.second.weapon;
                return gun.has_value() &&
                       std::ranges::any_of(
                           playerCells,
                           [&](Cell cell)
                           {
                               const glm::vec2 eyes =
                                   advanced_platformer::feetInCell(map.tileSize(), cell) -
                                   glm::vec2{0.0F, halfHeight};
                               return advanced_platformer::lineOfSight(map, eyes, target) &&
                                      shotReaches(map, *gun, eyes, target);
                           });
            });
    }

    bool inTestedRoom(const Route& route, Cell cell)
    {
        const Cell origin = originOf(route.catalog, route, route.testedSlot);
        return cell.x >= origin.x && cell.x < origin.x + route.catalog.roomSize.width &&
               cell.y >= origin.y && cell.y < origin.y + route.catalog.roomSize.height;
    }

    std::vector<std::string> npcsThePlayerCannotFight(
        const GeneratedLevel& level,
        const Route& route,
        const advanced_platformer::GameCatalogs& catalogs)
    {
        const advanced_platformer::TileMap map =
            advanced_platformer::composeTileMap(level.mapRows, level.tileLegend, catalogs.tiles);
        const Locations reached =
            reachableFrom(playerMoves(map, catalogs).forward, {{level.playerSpawn}});
        const advanced_platformer::Actor player = advanced_platformer::composePlayer(catalogs, 0);
        std::vector<std::string> unmet;
        for (const advanced_platformer::ActorPlacement& placement : level.actors)
        {
            if (!inTestedRoom(route, placement.spawn))
            {
                continue;
            }
            const std::vector<Cell> playerCells = standingCells(reached, placement.spawn);
            const bool playerReachesNpc = std::ranges::any_of(
                playerCells,
                [&](Cell cell)
                {
                    return cell == placement.spawn ||
                           cell == Cell{placement.spawn.x, placement.spawn.y + 1};
                });
            const advanced_platformer::Actor npc = placedNpc(map, placement, catalogs);
            if (!playerReachesNpc &&
                !playerShootsNpc(map, player, npc, playerCells, catalogs.items) &&
                !npcReachesPlayer(map, npc, playerCells))
            {
                unmet.push_back(
                    placement.definitionName + " in " +
                    spotIn(level, route.catalog, placement.spawn));
            }
        }
        std::ranges::sort(unmet);
        return unmet;
    }
}

TEST_CASE("Every placed NPC can fight the player in each route level", "[app][content][generation]")
{
    const advanced_platformer::GameCatalogs catalogs =
        advanced_platformer::loadGameCatalogs("assets/catalogs");
    const RoomPieces shipped = shippedPieces();
    std::vector<Route> routes = doorPairRoutes(shipped);
    std::ranges::move(startRoutes(shipped), std::back_inserter(routes));
    std::ranges::move(exitRoutes(shipped), std::back_inserter(routes));
    for (const Route& route : routes)
    {
        const std::optional<GeneratedLevel> level = generateRoute(route);
        if (!level.has_value())
        {
            continue;
        }
        const std::vector<std::string> unmet = npcsThePlayerCannotFight(*level, route, catalogs);
        for (const std::string& npc : unmet)
        {
            UNSCOPED_INFO(route.name << ": the player and the " << npc << " can never fight");
        }
        CHECK(unmet.empty());
    }
}
