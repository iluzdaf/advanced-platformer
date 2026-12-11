#include "advanced_platformer/physics/collision.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

#include <glm/vec2.hpp>

#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/coordinates.hpp"
#include "advanced_platformer/math/validation.hpp"
#include "advanced_platformer/world/tile_map.hpp"

namespace advanced_platformer
{
    namespace
    {
        int firstOverlappingTile(int tileSize, float minimum)
        {
            return static_cast<int>(std::floor(minimum / static_cast<float>(tileSize)));
        }

        int lastOverlappingTile(int tileSize, float maximum)
        {
            return static_cast<int>(std::ceil(maximum / static_cast<float>(tileSize))) - 1;
        }

        void validateBounds(const TileMap& map, const Aabb& bounds, glm::vec2 displacement)
        {
            if (!isFinite(bounds.topLeft) || !isFinite(bounds.size) || !isFinite(displacement) ||
                bounds.size.x <= 0.0F || bounds.size.y <= 0.0F)
            {
                throw std::invalid_argument("Collision requires finite, positive-sized bounds");
            }

            if (bounds.topLeft.x < 0.0F || rightOf(bounds) > map.pixelWidth() ||
                bottomOf(bounds) > map.pixelHeight())
            {
                throw std::invalid_argument("Collision bounds must begin inside the map walls");
            }
        }

        struct AxisView
        {
            int axis = 0;
            float alongExtent = 0.0F;
            int alongCount = 0;
            int acrossCount = 0;

            Cell cell(int along, int across) const
            {
                return axis == 0 ? Cell{along, across} : Cell{across, along};
            }
        };

        AxisView axisView(const TileMap& map, int axis)
        {
            return axis == 0 ? AxisView{0, map.pixelWidth(), map.width(), map.height()}
                             : AxisView{1, map.pixelHeight(), map.height(), map.width()};
        }

        enum class SurfaceKind
        {
            Blocking,
            Climbable
        };

        bool lineHasSurface(
            const TileMap& map,
            const AxisView& view,
            int along,
            int firstAcross,
            int lastAcross,
            SurfaceKind kind)
        {
            for (int across = firstAcross; across <= lastAcross; ++across)
            {
                const Cell cell = view.cell(along, across);
                if (kind == SurfaceKind::Climbable ? map.climbableAt(cell)
                                                   : map.blocksMovement(cell))
                {
                    return true;
                }
            }
            return false;
        }

        bool stopsRequestedMovement(float candidate, float requested)
        {
            if (requested > 0.0F)
            {
                return candidate >= 0.0F && candidate <= requested;
            }

            return candidate <= 0.0F && candidate >= requested;
        }

        struct AllowedMovement
        {
            float distance = 0.0F;
            bool hitTile = false;
        };

        AllowedMovement allowedMovement(
            const TileMap& map,
            const AxisView& view,
            const Aabb& bounds,
            float requested,
            SurfaceKind kind)
        {
            if (requested == 0.0F)
            {
                return {0.0F, false};
            }

            const int across = 1 - view.axis;
            const bool forward = requested > 0.0F;
            const float leadingEdge =
                bounds.topLeft[view.axis] + (forward ? bounds.size[view.axis] : 0.0F);
            const int firstAcross =
                std::max(0, firstOverlappingTile(map.tileSize(), bounds.topLeft[across]));
            const int lastAcross = std::min(
                view.acrossCount - 1,
                lastOverlappingTile(map.tileSize(), bounds.topLeft[across] + bounds.size[across]));
            const int firstAlong = forward ? firstOverlappingTile(map.tileSize(), leadingEdge)
                                           : lastOverlappingTile(map.tileSize(), leadingEdge);
            const float finalLeadingEdge = leadingEdge + requested;
            const int lastAlong = forward && finalLeadingEdge >= view.alongExtent ? view.alongCount
                                  : !forward && finalLeadingEdge <= 0.0F
                                      ? -1
                                      : firstOverlappingTile(map.tileSize(), finalLeadingEdge);
            const int step = forward ? 1 : -1;

            for (int along = firstAlong; forward ? along <= lastAlong : along >= lastAlong;
                 along += step)
            {
                if (!lineHasSurface(map, view, along, firstAcross, lastAcross, kind))
                {
                    continue;
                }

                const int tileEdge = forward ? along : along + 1;
                const float candidate = static_cast<float>(tileEdge * map.tileSize()) - leadingEdge;
                if (stopsRequestedMovement(candidate, requested))
                {
                    return {candidate, true};
                }
            }

            return {requested, false};
        }
    }

    CollisionContacts moveAndCollide(const TileMap& map, Aabb& bounds, glm::vec2 displacement)
    {
        validateBounds(map, bounds, displacement);

        CollisionContacts contacts;
        const AllowedMovement horizontal =
            allowedMovement(map, axisView(map, 0), bounds, displacement.x, SurfaceKind::Blocking);
        bounds.topLeft.x += horizontal.distance;
        if (horizontal.hitTile)
        {
            (displacement.x > 0.0F ? contacts.right : contacts.left) = true;
        }

        const AllowedMovement vertical =
            allowedMovement(map, axisView(map, 1), bounds, displacement.y, SurfaceKind::Blocking);
        bounds.topLeft.y += vertical.distance;
        if (vertical.hitTile)
        {
            (displacement.y > 0.0F ? contacts.ground : contacts.ceiling) = true;
        }
        return contacts;
    }

    namespace
    {
        CollisionContacts probeSurfaces(const TileMap& map, const Aabb& bounds, SurfaceKind kind)
        {
            validateBounds(map, bounds, {0.0F, 0.0F});
            constexpr float ProbeDistance = 0.01F;
            const AxisView horizontal = axisView(map, 0);
            const AxisView vertical = axisView(map, 1);
            return {
                allowedMovement(map, horizontal, bounds, -ProbeDistance, kind).hitTile,
                allowedMovement(map, horizontal, bounds, ProbeDistance, kind).hitTile,
                allowedMovement(map, vertical, bounds, ProbeDistance, kind).hitTile,
                allowedMovement(map, vertical, bounds, -ProbeDistance, kind).hitTile};
        }
    }

    CollisionContacts touchingSurfaces(const TileMap& map, const Aabb& bounds)
    {
        return probeSurfaces(map, bounds, SurfaceKind::Blocking);
    }

    CollisionContacts touchingClimbableSurfaces(const TileMap& map, const Aabb& bounds)
    {
        return probeSurfaces(map, bounds, SurfaceKind::Climbable);
    }

    std::optional<TouchDamage> touchDamageOverlapping(const TileMap& map, const Aabb& bounds)
    {
        const CellRange cells = cellsCovered(map.tileSize(), bounds);
        for (int row = cells.first.y; row <= cells.last.y; ++row)
        {
            for (int column = cells.first.x; column <= cells.last.x; ++column)
            {
                if (!map.contains({column, row}))
                {
                    continue;
                }
                const std::optional<TouchDamage>& touch =
                    map.definitionAt({column, row}).touchDamage;
                if (!touch.has_value())
                {
                    continue;
                }
                const glm::vec2 corner = cellCorner(map.tileSize(), {column, row});
                const auto side = static_cast<float>(map.tileSize());
                const Aabb hurting{
                    {corner.x, corner.y + side - touch->height}, {side, touch->height}};
                if (overlaps(bounds, hurting))
                {
                    return touch;
                }
            }
        }
        return std::nullopt;
    }

    bool bodyFits(const TileMap& map, const Aabb& bounds)
    {
        if (bounds.topLeft.x < 0.0F || rightOf(bounds) > map.pixelWidth() ||
            bottomOf(bounds) > map.pixelHeight())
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
        return !touchDamageOverlapping(map, bounds).has_value();
    }
}
