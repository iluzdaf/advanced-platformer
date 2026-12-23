#include "advanced_platformer/level/level_generator.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "advanced_platformer/level/placements.hpp"
#include "advanced_platformer/level/room_pieces.hpp"
#include "advanced_platformer/math/coordinates.hpp"

namespace advanced_platformer
{
    namespace
    {
        constexpr std::array AllSides{
            RoomSide::Left,
            RoomSide::Right,
            RoomSide::Up,
            RoomSide::Down};

        struct LevelRandom
        {
            std::uint64_t state = 0;
        };

        std::uint64_t nextRandom(LevelRandom& random)
        {
            random.state += 0x9E3779B97F4A7C15ULL;
            std::uint64_t mixed = random.state;
            mixed = (mixed ^ (mixed >> 30U)) * 0xBF58476D1CE4E5B9ULL;
            mixed = (mixed ^ (mixed >> 27U)) * 0x94D049BB133111EBULL;
            return mixed ^ (mixed >> 31U);
        }

        std::size_t randomBelow(LevelRandom& random, std::size_t count)
        {
            constexpr std::uint64_t Largest = std::numeric_limits<std::uint64_t>::max();
            const auto range = static_cast<std::uint64_t>(count);
            const std::uint64_t limit = Largest - (Largest % range);
            std::uint64_t value = nextRandom(random);
            while (value >= limit)
            {
                value = nextRandom(random);
            }
            return static_cast<std::size_t>(value % range);
        }

        struct RoomSlot
        {
            Cell grid;
            RoomDoors doors;
            int branch = 0;
            bool treasure = false;
        };

        struct RoomLayout
        {
            GridSize grid;
            std::vector<RoomSlot> rooms;
            std::size_t exit = 0;
        };

        struct RoomChoice
        {
            std::size_t piece = 0;
            bool mirrored = false;
        };
    }

    namespace
    {
        constexpr int LayoutAttempts = 200;
        constexpr int GrowthTriesPerRoom = 64;

        bool roomAt(const std::vector<RoomSlot>& rooms, Cell grid)
        {
            return std::ranges::any_of(
                rooms, [grid](const RoomSlot& room) { return room.grid == grid; });
        }

        int placedNeighbours(const std::vector<RoomSlot>& rooms, Cell grid)
        {
            return static_cast<int>(std::ranges::count_if(
                AllSides, [&](RoomSide side) { return roomAt(rooms, stepTowards(grid, side)); }));
        }

        bool canAdd(GridSize grid, const std::vector<RoomSlot>& rooms, Cell next)
        {
            return contains(grid, next) && !roomAt(rooms, next) &&
                   placedNeighbours(rooms, next) == 1;
        }

        void addRoom(std::vector<RoomSlot>& rooms, std::size_t parent, RoomSide side, int branch)
        {
            rooms[parent].doors = withDoor(rooms[parent].doors, side);
            rooms.push_back(
                {.grid = stepTowards(rooms[parent].grid, side),
                 .doors = withDoor(RoomDoors{}, oppositeOf(side)),
                 .branch = branch});
        }

        bool growMainRoute(
            GridSize grid,
            std::vector<RoomSlot>& rooms,
            int routeRooms,
            LevelRandom& random)
        {
            while (std::cmp_less(rooms.size(), routeRooms))
            {
                std::vector<RoomSide> open;
                for (const RoomSide side : AllSides)
                {
                    if (canAdd(grid, rooms, stepTowards(rooms.back().grid, side)))
                    {
                        open.push_back(side);
                    }
                }
                if (open.empty())
                {
                    return false;
                }
                addRoom(rooms, rooms.size() - 1, open[randomBelow(random, open.size())], 0);
            }
            return true;
        }

        bool growSideBranches(
            GridSize grid,
            std::vector<RoomSlot>& rooms,
            int roomCount,
            int sideBranchRooms,
            std::size_t exit,
            LevelRandom& random)
        {
            int tries = 0;
            while (std::cmp_less(rooms.size(), roomCount))
            {
                if (++tries > roomCount * GrowthTriesPerRoom)
                {
                    return false;
                }
                const std::size_t parent = randomBelow(random, rooms.size());
                const RoomSide side = AllSides[randomBelow(random, AllSides.size())];
                if (parent == exit || rooms[parent].branch >= sideBranchRooms ||
                    !canAdd(grid, rooms, stepTowards(rooms[parent].grid, side)))
                {
                    continue;
                }
                addRoom(rooms, parent, side, rooms[parent].branch + 1);
            }
            return true;
        }

        int mainRouteRooms(const RunSettings& run, int roomCount)
        {
            const int share = ((roomCount * run.mainRoutePercent) + 50) / 100;
            return std::clamp(share, 2, roomCount);
        }

        RoomLayout layoutBranches(const RunSettings& run, int roomCount, LevelRandom& random)
        {
            const GridSize grid = run.grid;
            if (roomCount < 2 || roomCount > grid.width * grid.height)
            {
                throw std::invalid_argument(
                    std::format(
                        "A level needs from 2 to {} rooms, not {}",
                        grid.width * grid.height,
                        roomCount));
            }
            const int routeRooms = mainRouteRooms(run, roomCount);
            for (int attempt = 0; attempt < LayoutAttempts; ++attempt)
            {
                std::vector<RoomSlot> rooms{{.grid = {grid.width / 2, grid.height / 2}}};
                if (!growMainRoute(grid, rooms, routeRooms, random))
                {
                    continue;
                }
                const std::size_t exit = rooms.size() - 1;
                if (growSideBranches(grid, rooms, roomCount, run.sideBranchRooms, exit, random))
                {
                    return {.grid = grid, .rooms = std::move(rooms), .exit = exit};
                }
            }
            throw std::invalid_argument(
                std::format(
                    "Could not grow {} rooms with a {}-room main route in a {} by {} grid",
                    roomCount,
                    routeRooms,
                    grid.width,
                    grid.height));
        }

        int roomsApart(Cell first, Cell second)
        {
            return std::abs(first.x - second.x) + std::abs(first.y - second.y);
        }

        std::vector<RoomSide> openSides(
            GridSize grid,
            const std::vector<RoomSlot>& rooms,
            Cell from,
            Cell to,
            int roomsLeft)
        {
            std::vector<RoomSide> open;
            std::ranges::copy_if(
                AllSides,
                std::back_inserter(open),
                [&](RoomSide side)
                {
                    const Cell next = stepTowards(from, side);
                    return contains(grid, next) && !roomAt(rooms, next) &&
                           roomsApart(next, to) <= roomsLeft;
                });
            return open;
        }

        void openDoorBetween(RoomSlot& first, RoomSlot& second)
        {
            for (const RoomSide side : AllSides)
            {
                if (stepTowards(first.grid, side) == second.grid)
                {
                    first.doors = withDoor(first.doors, side);
                    second.doors = withDoor(second.doors, oppositeOf(side));
                }
            }
        }

        bool joinWithRooms(
            GridSize grid,
            std::vector<RoomSlot>& rooms,
            std::size_t from,
            std::size_t to,
            int newRooms,
            LevelRandom& random)
        {
            std::size_t last = from;
            for (int left = newRooms; left > 0; --left)
            {
                const std::vector<RoomSide> open =
                    openSides(grid, rooms, rooms[last].grid, rooms[to].grid, left);
                if (open.empty())
                {
                    return false;
                }
                addRoom(rooms, last, open[randomBelow(random, open.size())], 0);
                last = rooms.size() - 1;
            }
            openDoorBetween(rooms[last], rooms[to]);
            return roomsApart(rooms[last].grid, rooms[to].grid) == 1;
        }

        std::vector<int> routeLengths(int routeRooms, LevelRandom& random)
        {
            constexpr int SharedRooms = 2;
            const int routes = routesThrough(routeRooms);
            const int rooms = routeRooms - SharedRooms;
            const bool even =
                routes == 2 ? rooms > 2 && randomBelow(random, 2) == 0 : rooms % 2 == 0;
            std::vector<int> lengths(static_cast<std::size_t>(routes), even ? 2 : 1);
            int left = rooms - (routes * lengths.front());
            while (left > 0)
            {
                lengths[randomBelow(random, lengths.size())] += 2;
                left -= 2;
            }
            return lengths;
        }

        std::vector<Cell> meetingCells(
            GridSize grid,
            const std::vector<RoomSlot>& rooms,
            Cell from,
            int shortestRoute)
        {
            std::vector<Cell> cells;
            for (int row = 0; row < grid.height; ++row)
            {
                for (int column = 0; column < grid.width; ++column)
                {
                    const Cell cell{column, row};
                    const int between = roomsApart(from, cell) - 1;
                    if (between > 0 && between <= shortestRoute &&
                        (shortestRoute - between) % 2 == 0 && !roomAt(rooms, cell))
                    {
                        cells.push_back(cell);
                    }
                }
            }
            return cells;
        }

        bool addRoomBeside(
            GridSize grid,
            std::vector<RoomSlot>& rooms,
            std::size_t parent,
            LevelRandom& random)
        {
            const RoomSide side = AllSides[randomBelow(random, AllSides.size())];
            const Cell cell = stepTowards(rooms[parent].grid, side);
            if (!contains(grid, cell) || roomAt(rooms, cell))
            {
                return false;
            }
            addRoom(rooms, parent, side, 0);
            return true;
        }

        constexpr std::size_t RouteSplit = 1;
        constexpr std::size_t RouteMeeting = 2;
        constexpr std::size_t RouteExit = 3;

        bool growRoutes(
            GridSize grid,
            std::vector<RoomSlot>& rooms,
            int routeRooms,
            LevelRandom& random)
        {
            const std::vector<int> lengths = routeLengths(routeRooms, random);
            const auto column = randomBelow(random, static_cast<std::size_t>(grid.width));
            const auto row = randomBelow(random, static_cast<std::size_t>(grid.height));
            rooms.push_back({.grid = {static_cast<int>(column), static_cast<int>(row)}});
            if (!addRoomBeside(grid, rooms, 0, random))
            {
                return false;
            }
            const std::vector<Cell> meetings =
                meetingCells(grid, rooms, rooms[RouteSplit].grid, std::ranges::min(lengths));
            if (meetings.empty())
            {
                return false;
            }
            rooms.push_back({.grid = meetings[randomBelow(random, meetings.size())]});
            return addRoomBeside(grid, rooms, RouteMeeting, random) &&
                   std::ranges::all_of(
                       lengths,
                       [&](int length)
                       {
                           return joinWithRooms(
                               grid, rooms, RouteSplit, RouteMeeting, length, random);
                       });
        }

        bool treasurePieceFits(const RoomPieces& roomPieces, RoomDoors doors)
        {
            return std::ranges::any_of(
                roomPieces.pieces,
                [&](const RoomPiece& piece)
                {
                    return piece.role != RoomRole::Start && piece.role != RoomRole::Exit &&
                           !piece.pickups.empty() &&
                           (piece.doors == doors ||
                            (piece.mirror && mirroredDoors(piece.doors) == doors));
                });
        }

        struct RoomWall
        {
            std::size_t room = 0;
            RoomSide side = RoomSide::Left;
        };

        bool addDeadEnd(
            const RoomPieces& roomPieces,
            std::vector<RoomSlot>& rooms,
            std::vector<std::size_t>& parents,
            bool treasure,
            LevelRandom& random)
        {
            std::vector<RoomWall> walls;
            for (const std::size_t room : parents)
            {
                for (const RoomSide side : AllSides)
                {
                    if (canAdd(roomPieces.run.grid, rooms, stepTowards(rooms[room].grid, side)) &&
                        (!treasure ||
                         treasurePieceFits(roomPieces, withDoor({}, oppositeOf(side)))))
                    {
                        walls.push_back({room, side});
                    }
                }
            }
            if (walls.empty())
            {
                return false;
            }
            const RoomWall wall = walls[randomBelow(random, walls.size())];
            addRoom(rooms, wall.room, wall.side, 1);
            rooms.back().treasure = treasure;
            std::erase(parents, wall.room);
            return true;
        }

        bool addDeadEnds(
            const RoomPieces& roomPieces,
            std::vector<RoomSlot>& rooms,
            int deadEnds,
            LevelRandom& random)
        {
            std::vector<std::size_t> parents(rooms.size() - RouteExit - 1);
            std::iota(parents.begin(), parents.end(), RouteExit + 1);
            const int treasures = std::max(1, deadEnds - 1);
            for (int deadEnd = 0; deadEnd < deadEnds; ++deadEnd)
            {
                if (!addDeadEnd(roomPieces, rooms, parents, deadEnd < treasures, random))
                {
                    return false;
                }
            }
            return true;
        }

        RoomLayout layoutRoutes(
            const RoomPieces& roomPieces,
            int roomsPerDeadEnd,
            int roomCount,
            LevelRandom& random)
        {
            constexpr int RouteAttempts = 20000;
            const GridSize grid = roomPieces.run.grid;
            const int deadEnds = deadEndsIn(roomCount, roomsPerDeadEnd);
            const int routeRooms = routeRoomsIn(roomCount, roomsPerDeadEnd);
            const int attempts = routesThrough(routeRooms) > 0 ? RouteAttempts : 0;
            for (int attempt = 0; attempt < attempts; ++attempt)
            {
                std::vector<RoomSlot> rooms;
                if (growRoutes(grid, rooms, routeRooms, random) &&
                    addDeadEnds(roomPieces, rooms, deadEnds, random))
                {
                    return {.grid = grid, .rooms = std::move(rooms), .exit = RouteExit};
                }
            }
            throw std::invalid_argument(
                std::format(
                    "Could not lay out {} rooms as separate routes with {} dead ends in a {} by {} "
                    "grid",
                    roomCount,
                    deadEnds,
                    grid.width,
                    grid.height));
        }

        RoomLayout layoutRooms(const RoomPieces& roomPieces, int roomCount, LevelRandom& random)
        {
            const RunSettings& run = roomPieces.run;
            return run.roomsPerDeadEnd.has_value()
                       ? layoutRoutes(roomPieces, *run.roomsPerDeadEnd, roomCount, random)
                       : layoutBranches(run, roomCount, random);
        }

        std::string doorNames(RoomDoors doors)
        {
            std::string result;
            for (const RoomSide side : AllSides)
            {
                if (hasDoor(doors, side))
                {
                    result += result.empty() ? "" : ", ";
                    result += nameOf(side);
                }
            }
            return result;
        }

        std::string_view roleNeeded(std::size_t room, const RoomLayout& layout)
        {
            if (room == 0)
            {
                return "start";
            }
            if (room == layout.exit)
            {
                return "exit";
            }
            return layout.rooms[room].treasure ? "treasure" : "corridor, shaft or arena";
        }

        bool roleFits(RoomRole role, std::size_t room, const RoomLayout& layout)
        {
            if (room == 0)
            {
                return role == RoomRole::Start;
            }
            if (room == layout.exit)
            {
                return role == RoomRole::Exit;
            }
            return role != RoomRole::Start && role != RoomRole::Exit;
        }

        std::vector<RoomChoice> candidatesFor(
            const RoomPieces& roomPieces,
            const RoomLayout& layout,
            std::size_t room)
        {
            const RoomDoors doors = layout.rooms[room].doors;
            std::vector<RoomChoice> candidates;
            for (std::size_t piece = 0; piece < roomPieces.pieces.size(); ++piece)
            {
                const RoomPiece& candidate = roomPieces.pieces[piece];
                if (!roleFits(candidate.role, room, layout) ||
                    (layout.rooms[room].treasure && candidate.pickups.empty()))
                {
                    continue;
                }
                if (candidate.doors == doors)
                {
                    candidates.push_back({piece, false});
                }
                if (candidate.mirror && mirroredDoors(candidate.doors) == doors)
                {
                    candidates.push_back({piece, true});
                }
            }
            return candidates;
        }

        RoomChoice chooseRoom(
            const RoomPieces& roomPieces,
            const RoomLayout& layout,
            std::size_t room,
            LevelRandom& random)
        {
            const std::vector<RoomChoice> candidates = candidatesFor(roomPieces, layout, room);
            if (candidates.empty())
            {
                throw std::invalid_argument(
                    std::format(
                        "no {} piece has doors {}",
                        roleNeeded(room, layout),
                        doorNames(layout.rooms[room].doors)));
            }
            return candidates[randomBelow(random, candidates.size())];
        }

        std::vector<RoomChoice> chooseRooms(
            const RoomPieces& roomPieces,
            const RoomLayout& layout,
            LevelRandom& random)
        {
            std::vector<RoomChoice> choices;
            choices.reserve(layout.rooms.size());
            for (std::size_t room = 0; room < layout.rooms.size(); ++room)
            {
                choices.push_back(chooseRoom(roomPieces, layout, room, random));
            }
            return choices;
        }

        std::string roomName(std::size_t room)
        {
            return std::format("room{}", room);
        }

        GeneratedLevel stitchRooms(
            const RoomPieces& roomPieces,
            const RoomLayout& layout,
            const std::vector<RoomChoice>& choices,
            std::optional<std::size_t> placingRoom)
        {
            Cell least = layout.rooms.front().grid;
            Cell most = least;
            for (const RoomSlot& room : layout.rooms)
            {
                least = {std::min(least.x, room.grid.x), std::min(least.y, room.grid.y)};
                most = {std::max(most.x, room.grid.x), std::max(most.y, room.grid.y)};
            }
            const GridSize size = roomPieces.roomSize;
            const GridSize stride{size.width - 1, size.height - 1};
            const int width = ((most.x - least.x) * stride.width) + size.width;
            const int height = ((most.y - least.y) * stride.height) + size.height;

            const char solid = roomPieces.pieces.at(choices.front().piece).rows.front().front();
            GeneratedLevel level;
            level.tileLegend = roomPieces.tileLegend;
            level.mapRows.assign(
                static_cast<std::size_t>(height),
                std::string(static_cast<std::size_t>(width), solid));

            for (std::size_t room = 0; room < layout.rooms.size(); ++room)
            {
                const RoomSlot& slot = layout.rooms[room];
                const RoomChoice choice = choices[room];
                const RoomPiece& piece = roomPieces.pieces.at(choice.piece);
                const Cell origin{
                    (slot.grid.x - least.x) * stride.width,
                    (slot.grid.y - least.y) * stride.height};
                level.rooms.push_back({.piece = piece.name, .origin = origin, .size = size});
                const auto placed = [&](Cell cell)
                {
                    const int column = choice.mirrored ? size.width - 1 - cell.x : cell.x;
                    return Cell{origin.x + column, origin.y + cell.y};
                };
                for (int row = 0; row < size.height; ++row)
                {
                    for (int column = 0; column < size.width; ++column)
                    {
                        const int source = choice.mirrored ? size.width - 1 - column : column;
                        const char symbol = piece.rows[static_cast<std::size_t>(row)]
                                                      [static_cast<std::size_t>(source)];
                        const Cell cell{origin.x + column, origin.y + row};
                        level.mapRows[static_cast<std::size_t>(cell.y)]
                                     [static_cast<std::size_t>(cell.x)] = symbol;
                    }
                }
                if (piece.playerSpawn.has_value())
                {
                    level.playerSpawn = placed(*piece.playerSpawn);
                }
                if (piece.exit.has_value())
                {
                    level.exit = *piece.exit;
                    level.exit.spawn = placed(piece.exit->spawn);
                }
                if (placingRoom.has_value() && room != *placingRoom)
                {
                    continue;
                }
                for (ActorPlacement actor : piece.actors)
                {
                    actor.id = std::format("{}_{}", roomName(room), actor.id);
                    actor.spawn = placed(actor.spawn);
                    if (actor.patrol.has_value())
                    {
                        actor.patrol = PatrolPlacement{
                            placed(actor.patrol->first), placed(actor.patrol->second)};
                    }
                    level.actors.push_back(std::move(actor));
                }
                for (PickupPlacement pickup : piece.pickups)
                {
                    pickup.id = std::format("{}_{}", roomName(room), pickup.id);
                    pickup.spawn = placed(pickup.spawn);
                    level.pickups.push_back(std::move(pickup));
                }
            }
            return level;
        }

        int roomsForLevel(const RunSettings& run, int levelNumber)
        {
            if (levelNumber <= 0)
            {
                throw std::invalid_argument(
                    std::format("Level {}: level numbers start at 1", levelNumber));
            }
            const std::int64_t rooms =
                run.firstRooms + (static_cast<std::int64_t>(levelNumber - 1) * run.roomsPerLevel);
            return static_cast<int>(std::min<std::int64_t>(rooms, run.maxRooms));
        }
    }

    namespace
    {
        struct FocusLayout
        {
            RoomLayout layout;
            std::size_t focus = 0;
        };

        RoomSlot leafTowards(Cell grid, RoomSide side)
        {
            return {
                .grid = stepTowards(grid, side), .doors = withDoor(RoomDoors{}, oppositeOf(side))};
        }

        std::vector<FocusLayout> focusLayouts(const RoomPiece& piece, GridSize grid)
        {
            const Cell centre{grid.width / 2, grid.height / 2};
            const RoomSlot focus{.grid = centre, .doors = piece.doors};
            std::vector<RoomSide> doors;
            std::ranges::copy_if(
                AllSides,
                std::back_inserter(doors),
                [&](RoomSide side) { return hasDoor(piece.doors, side); });
            std::vector<FocusLayout> layouts;
            const auto withLeaves = [&](std::vector<RoomSlot> rooms, RoomSide skipped)
            {
                for (const RoomSide side : doors)
                {
                    if (side != skipped)
                    {
                        rooms.push_back(leafTowards(centre, side));
                    }
                }
                return rooms;
            };
            if (piece.role == RoomRole::Start)
            {
                for (const RoomSide exit : doors)
                {
                    std::vector<RoomSlot> rooms =
                        withLeaves({focus, leafTowards(centre, exit)}, exit);
                    layouts.push_back({{.grid = grid, .rooms = std::move(rooms), .exit = 1}, 0});
                }
                return layouts;
            }
            for (const RoomSide start : doors)
            {
                if (piece.role == RoomRole::Exit)
                {
                    std::vector<RoomSlot> rooms =
                        withLeaves({leafTowards(centre, start), focus}, start);
                    layouts.push_back({{.grid = grid, .rooms = std::move(rooms), .exit = 1}, 1});
                    continue;
                }
                if (doors.size() == 1)
                {
                    const Cell startGrid = stepTowards(centre, start);
                    for (const RoomSide onward : AllSides)
                    {
                        if (onward == oppositeOf(start))
                        {
                            continue;
                        }
                        const RoomSlot startRoom{
                            .grid = startGrid,
                            .doors = withDoor(withDoor(RoomDoors{}, oppositeOf(start)), onward)};
                        layouts.push_back(
                            {{.grid = grid,
                              .rooms = {startRoom, focus, leafTowards(startGrid, onward)},
                              .exit = 2},
                             1});
                    }
                    continue;
                }
                for (const RoomSide exit : doors)
                {
                    if (exit == start)
                    {
                        continue;
                    }
                    std::vector<RoomSlot> rooms{
                        leafTowards(centre, start), focus, leafTowards(centre, exit)};
                    for (const RoomSide side : doors)
                    {
                        if (side != start && side != exit)
                        {
                            rooms.push_back(leafTowards(centre, side));
                        }
                    }
                    layouts.push_back({{.grid = grid, .rooms = std::move(rooms), .exit = 2}, 1});
                }
            }
            return layouts;
        }

        bool everyRoomHasAPiece(const RoomPieces& roomPieces, const FocusLayout& candidate)
        {
            const RoomLayout& layout = candidate.layout;
            for (std::size_t room = 0; room < layout.rooms.size(); ++room)
            {
                if (!contains(layout.grid, layout.rooms[room].grid))
                {
                    return false;
                }
                if (room != candidate.focus && candidatesFor(roomPieces, layout, room).empty())
                {
                    return false;
                }
            }
            return true;
        }

        GeneratedLevel generateFocusLevel(
            const RoomPieces& roomPieces,
            const std::string& focusPiece,
            LevelRandom& random)
        {
            const auto piece = std::ranges::find(roomPieces.pieces, focusPiece, &RoomPiece::name);
            if (piece == roomPieces.pieces.end())
            {
                throw std::invalid_argument(std::format("no piece is named {}", focusPiece));
            }
            std::vector<FocusLayout> layouts = focusLayouts(*piece, roomPieces.run.grid);
            std::erase_if(
                layouts,
                [&](const FocusLayout& candidate)
                { return !everyRoomHasAPiece(roomPieces, candidate); });
            if (layouts.empty())
            {
                throw std::invalid_argument(
                    std::format(
                        "no pieces can lead into {} through its doors and on to an exit",
                        focusPiece));
            }
            const FocusLayout& chosen = layouts[randomBelow(random, layouts.size())];
            std::vector<RoomChoice> choices;
            choices.reserve(chosen.layout.rooms.size());
            for (std::size_t room = 0; room < chosen.layout.rooms.size(); ++room)
            {
                choices.push_back(
                    room == chosen.focus
                        ? RoomChoice{static_cast<std::size_t>(piece - roomPieces.pieces.begin()), false}
                        : chooseRoom(roomPieces, chosen.layout, room, random));
            }
            return stitchRooms(roomPieces, chosen.layout, choices, chosen.focus);
        }
    }

    GeneratedLevel generateLevel(
        const RoomPieces& roomPieces,
        int levelNumber,
        std::uint32_t seed,
        std::string_view levelName)
    {
        LevelRandom random{seed};
        const int roomCount = roomsForLevel(roomPieces.run, levelNumber);
        if (roomPieces.run.focusPiece.has_value())
        {
            try
            {
                return generateFocusLevel(roomPieces, *roomPieces.run.focusPiece, random);
            }
            catch (const std::invalid_argument& error)
            {
                throw std::invalid_argument(std::format("{}: {}", levelName, error.what()));
            }
        }
        const RoomLayout layout = layoutRooms(roomPieces, roomCount, random);
        std::vector<RoomChoice> choices;
        try
        {
            choices = chooseRooms(roomPieces, layout, random);
        }
        catch (const std::invalid_argument& error)
        {
            throw std::invalid_argument(std::format("{}: {}", levelName, error.what()));
        }
        return stitchRooms(roomPieces, layout, choices, std::nullopt);
    }

    std::uint32_t runLevelSeed(std::uint32_t runSeed, int levelNumber)
    {
        LevelRandom random{
            (static_cast<std::uint64_t>(runSeed) << 32U) | static_cast<std::uint32_t>(levelNumber)};
        return static_cast<std::uint32_t>(nextRandom(random) >> 32U);
    }

    std::uint32_t nextRunSeed(std::uint32_t runSeed)
    {
        LevelRandom random{runSeed};
        return static_cast<std::uint32_t>(nextRandom(random) >> 32U);
    }
}
