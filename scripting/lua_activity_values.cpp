#include "lua_activity_values.hpp"

#include <cmath>
#include <format>
#include <initializer_list>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>

#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/math/validation.hpp"
#include "advanced_platformer/navigation/navigation_path.hpp"
#include "advanced_platformer/npc/npc_activity_scripts.hpp"

// NOLINTBEGIN(misc-include-cleaner)
#include <sol/sol.hpp>

namespace advanced_platformer
{
    float number(const sol::object& object, std::string_view field)
    {
        if (object.get_type() != sol::type::number)
        {
            throw std::invalid_argument(std::format("{} must be a number", field));
        }
        const double value = object.as<double>();
        if (!std::isfinite(value) ||
            value < -static_cast<double>(std::numeric_limits<float>::max()) ||
            value > static_cast<double>(std::numeric_limits<float>::max()))
        {
            throw std::invalid_argument(std::format("{} must be finite", field));
        }
        return static_cast<float>(value);
    }

    sol::object luaVector(sol::state& lua, glm::vec2 value)
    {
        return sol::make_object(lua, value);
    }

    namespace
    {

        bool boolean(const sol::object& object, std::string_view field)
        {
            if (object.get_type() != sol::type::boolean)
            {
                throw std::invalid_argument(std::format("{} must be true or false", field));
            }
            return object.as<bool>();
        }

        ClimbGrip climbGrip(const sol::object& object, std::string_view field)
        {
            if (object.get_type() == sol::type::string)
            {
                const std::string name = object.as<std::string>();
                if (name == "keep")
                {
                    return ClimbGrip::Keep;
                }
                if (name == "hold")
                {
                    return ClimbGrip::Hold;
                }
                if (name == "release")
                {
                    return ClimbGrip::Release;
                }
            }
            throw std::invalid_argument(
                std::format("{} must be \"keep\", \"hold\" or \"release\"", field));
        }

        glm::vec2 vector(const sol::object& object, std::string_view field)
        {
            if (object.get_type() == sol::type::userdata && object.is<glm::vec2>())
            {
                const glm::vec2 value = object.as<glm::vec2>();
                requireFinite(value, std::string(field).c_str());
                return value;
            }
            if (!object.is<sol::table>())
            {
                throw std::invalid_argument(
                    std::format("{} must be a vec2 or an {{x, y}} table", field));
            }
            const sol::table table = object.as<sol::table>();
            rejectUnknownFields(table, {"x", "y"}, field);
            return {
                number(table.get<sol::object>("x"), std::format("{}.x", field)),
                number(table.get<sol::object>("y"), std::format("{}.y", field))};
        }

    }

    void rejectUnknownFields(
        const sol::table& table,
        std::initializer_list<std::string_view> allowed,
        std::string_view subject)
    {
        for (const auto& [keyObject, value] : table)
        {
            (void)value;
            if (!keyObject.is<std::string>())
            {
                throw std::invalid_argument(
                    std::format("{} has a field whose name is not text", subject));
            }
            const std::string key = keyObject.as<std::string>();
            bool known = false;
            for (std::string_view name : allowed)
            {
                known = known || name == key;
            }
            if (!known)
            {
                throw std::invalid_argument(std::format("{} has unknown field '{}'", subject, key));
            }
        }
    }

    namespace
    {
        const char* routeStatusName(NavigationPathStatus status)
        {
            switch (status)
            {
            case NavigationPathStatus::Found:
                return "found";
            case NavigationPathStatus::Unreachable:
                return "unreachable";
            case NavigationPathStatus::Deferred:
                return "deferred";
            }
            return "unknown";
        }

        template <typename Value> int arraySize(const Value& values)
        {
            return static_cast<int>(values.size());
        }

        struct HeldSnapshot
        {
            NpcActivitySnapshot snapshot;
        };

        const char HeldSnapshotKey = 0;
        const char HeldSnapshotType = 0;
        const char SnapshotViewType = 0;

        sol::object optionalField(const sol::state_view& lua, const std::optional<glm::vec2>& value)
        {
            return value.has_value() ? sol::make_object(lua, *value) : sol::lua_nil;
        }

        sol::object optionalField(
            const sol::state_view& lua,
            const std::optional<std::string>& value)
        {
            return value.has_value() ? sol::make_object(lua, *value) : sol::lua_nil;
        }

        sol::table factsTable(sol::state_view lua, const NpcFacts& known)
        {
            constexpr int FixedFacts = 18;
            sol::table facts = lua.create_table(0, FixedFacts + arraySize(known.scripted));
            facts.raw_set(
                "targetKnown",
                known.targetKnown,
                "targetVisible",
                known.targetVisible,
                "targetInPrimaryRange",
                known.targetInPrimaryRange,
                "primaryReady",
                known.primaryReady,
                "primaryActive",
                known.primaryActive,
                "targetInSecondaryRange",
                known.targetInSecondaryRange,
                "secondaryReady",
                known.secondaryReady,
                "secondaryActive",
                known.secondaryActive,
                "targetWithinStandoffDistance",
                known.targetWithinStandoffDistance);
            facts.raw_set(
                "heardLanding",
                known.heardLanding,
                "heardShot",
                known.heardShot,
                "recentlyHit",
                known.recentlyHit,
                "targetOnSameSurface",
                known.targetOnSameSurface,
                "targetWithinNoticeDistance",
                known.targetWithinNoticeDistance,
                "movementBlocked",
                known.movementBlocked,
                "hasPatrol",
                known.hasPatrol,
                "searches",
                known.searches,
                "searchTimeUp",
                known.searchTimeUp);
            for (const auto& [name, holds] : known.scripted)
            {
                facts.raw_set(name, holds);
            }
            return facts;
        }

        sol::table pickupsTable(sol::state_view lua, const std::vector<NpcPickupSnapshot>& seen)
        {
            sol::table pickups = lua.create_table(arraySize(seen), 0);
            int index = 0;
            for (const NpcPickupSnapshot& pickup : seen)
            {
                sol::table entry = lua.create_table(0, 4);
                entry.raw_set(
                    "feet", pickup.feet, "item", pickup.item, "quantity", pickup.quantity);
                if (pickup.breakableBelow.has_value())
                {
                    entry.raw_set("breakableBelow", *pickup.breakableBelow);
                }
                pickups.raw_set(++index, entry);
            }
            return pickups;
        }

        template <typename Value>
        sol::table listTable(sol::state_view lua, const std::vector<Value>& values)
        {
            sol::table list = lua.create_table(arraySize(values), 0);
            int index = 0;
            for (const Value& value : values)
            {
                list.raw_set(++index, value);
            }
            return list;
        }

        sol::table shotsTable(sol::state_view lua, const std::vector<NpcShotSnapshot>& seen)
        {
            sol::table shots = lua.create_table(arraySize(seen), 0);
            int index = 0;
            for (const NpcShotSnapshot& shot : seen)
            {
                sol::table entry = lua.create_table(0, 2);
                entry.raw_set("center", shot.center, "velocity", shot.velocity);
                shots.raw_set(++index, entry);
            }
            return shots;
        }

        sol::object snapshotField(
            sol::state_view lua,
            const NpcActivitySnapshot& snapshot,
            std::string_view key)
        {
            if (key == "feet")
            {
                return sol::make_object(lua, snapshot.feet);
            }
            if (key == "center")
            {
                return sol::make_object(lua, snapshot.center);
            }
            if (key == "health")
            {
                if (!snapshot.health.has_value())
                {
                    return sol::lua_nil;
                }
                sol::table health = lua.create_table(0, 2);
                health.raw_set(
                    "current", snapshot.health->current, "maximum", snapshot.health->maximum);
                return health;
            }
            if (key == "carried")
            {
                sol::table carried = lua.create_table(0, arraySize(snapshot.carried));
                for (const auto& [item, quantity] : snapshot.carried)
                {
                    carried.raw_set(item, quantity);
                }
                return carried;
            }
            if (key == "equipped")
            {
                return optionalField(lua, snapshot.equipped);
            }
            if (key == "targetFeet")
            {
                return optionalField(lua, snapshot.targetFeet);
            }
            if (key == "lastKnownTargetFeet")
            {
                return sol::make_object(lua, snapshot.lastKnownTargetFeet);
            }
            if (key == "targetCenter")
            {
                return optionalField(lua, snapshot.targetCenter);
            }
            if (key == "targetKind")
            {
                return optionalField(lua, snapshot.targetKind);
            }
            if (key == "patrol")
            {
                if (!snapshot.patrol.has_value())
                {
                    return sol::lua_nil;
                }
                sol::table patrol = lua.create_table(0, 3);
                patrol.raw_set(
                    "firstFeet",
                    snapshot.patrol->firstFeet,
                    "secondFeet",
                    snapshot.patrol->secondFeet,
                    "headingToSecond",
                    snapshot.patrol->headingToSecond);
                return patrol;
            }
            if (key == "footing")
            {
                if (!snapshot.footing.has_value())
                {
                    return sol::lua_nil;
                }
                sol::table footing = lua.create_table(0, 2);
                footing.raw_set("left", snapshot.footing->left, "right", snapshot.footing->right);
                return footing;
            }
            if (key == "stateElapsed")
            {
                return sol::make_object(lua, snapshot.facts.stateElapsed);
            }
            if (key == "routeStatus")
            {
                return snapshot.routeStatus.has_value()
                           ? sol::make_object(lua, routeStatusName(*snapshot.routeStatus))
                           : sol::lua_nil;
            }
            if (key == "routeComplete")
            {
                return sol::make_object(lua, snapshot.routeComplete);
            }
            if (key == "exitFeet")
            {
                return optionalField(lua, snapshot.exitFeet);
            }
            if (key == "pickups")
            {
                return pickupsTable(lua, snapshot.pickups);
            }
            if (key == "unexploredDoors")
            {
                return listTable(lua, snapshot.unexploredDoors);
            }
            if (key == "roomsToUnexploredDoors")
            {
                return listTable(lua, snapshot.roomsToUnexploredDoors);
            }
            if (key == "shots")
            {
                return shotsTable(lua, snapshot.shots);
            }
            if (key == "ceilingAbove")
            {
                return optionalField(lua, snapshot.ceilingAbove);
            }
            if (key == "facts")
            {
                return factsTable(lua, snapshot.facts);
            }
            return sol::lua_nil;
        }

        int readSnapshotField(lua_State* state)
        {
            if (lua_type(state, 2) != LUA_TSTRING)
            {
                lua_pushnil(state);
                return 1;
            }
            lua_rawgetp(state, 1, &HeldSnapshotKey);
            const auto* held = static_cast<const HeldSnapshot*>(lua_touserdata(state, -1));
            lua_pop(state, 1);
            if (held == nullptr)
            {
                lua_pushnil(state);
                return 1;
            }
            std::size_t length = 0;
            const char* text = lua_tolstring(state, 2, &length);
            const sol::object value = snapshotField(
                sol::state_view(state), held->snapshot, std::string_view(text, length));
            value.push(state);
            if (!lua_isnil(state, -1))
            {
                lua_pushvalue(state, 2);
                lua_pushvalue(state, -2);
                lua_rawset(state, 1);
            }
            return 1;
        }

        int releaseHeldSnapshot(lua_State* state)
        {
            static_cast<HeldSnapshot*>(lua_touserdata(state, 1))->~HeldSnapshot();
            return 0;
        }

        void pushMetatable(
            lua_State* state,
            const char* key,
            lua_CFunction function,
            const char* event)
        {
            if (lua_rawgetp(state, LUA_REGISTRYINDEX, key) == LUA_TTABLE)
            {
                return;
            }
            lua_pop(state, 1);
            lua_createtable(state, 0, 1);
            lua_pushcfunction(state, function);
            lua_setfield(state, -2, event);
            lua_pushvalue(state, -1);
            lua_rawsetp(state, LUA_REGISTRYINDEX, key);
        }
    }

    sol::table luaSnapshot(sol::state& lua, const NpcActivitySnapshot& snapshot)
    {
        lua_State* state = lua.lua_state();
        lua_createtable(state, 0, 4);
        void* memory = lua_newuserdatauv(state, sizeof(HeldSnapshot), 0);
        new (memory) HeldSnapshot{snapshot};
        pushMetatable(state, &HeldSnapshotType, releaseHeldSnapshot, "__gc");
        lua_setmetatable(state, -2);
        lua_rawsetp(state, -2, &HeldSnapshotKey);
        pushMetatable(state, &SnapshotViewType, readSnapshotField, "__index");
        lua_setmetatable(state, -2);
        return sol::stack::pop<sol::table>(state);
    }

    NpcActivityCommand commandFrom(const sol::object& object)
    {
        NpcActivityCommand command;
        if (!object.valid() || object.get_type() == sol::type::lua_nil)
        {
            return command;
        }
        if (!object.is<sol::table>())
        {
            throw std::invalid_argument("an activity update must return a command table or nil");
        }

        const sol::table table = object.as<sol::table>();
        rejectUnknownFields(
            table,
            {"direction",
             "aimDirection",
             "jumpPressed",
             "jumpHeld",
             "primaryAttackPressed",
             "secondaryAttackPressed",
             "climbGrip",
             "avoidLedges",
             "routeTo",
             "aimAt",
             "clearRoute",
             "turnPatrol",
             "useItem"},
            "an activity command");

        const auto readVector = [&](std::string_view name, glm::vec2& destination)
        {
            const sol::object value = table.get<sol::object>(name);
            if (value.valid() && value.get_type() != sol::type::lua_nil)
            {
                destination = vector(value, std::format("command.{}", name));
            }
        };
        const auto readOptionalVector =
            [&](std::string_view name, std::optional<glm::vec2>& destination)
        {
            const sol::object value = table.get<sol::object>(name);
            if (value.valid() && value.get_type() != sol::type::lua_nil)
            {
                destination = vector(value, std::format("command.{}", name));
            }
        };
        const auto readClimbGrip = [&](std::string_view name, ClimbGrip& destination)
        {
            const sol::object value = table.get<sol::object>(name);
            if (value.valid() && value.get_type() != sol::type::lua_nil)
            {
                destination = climbGrip(value, std::format("command.{}", name));
            }
        };
        const auto readBoolean = [&](std::string_view name, bool& destination)
        {
            const sol::object value = table.get<sol::object>(name);
            if (value.valid() && value.get_type() != sol::type::lua_nil)
            {
                destination = boolean(value, std::format("command.{}", name));
            }
        };

        readVector("direction", command.intentions.direction);
        readVector("aimDirection", command.intentions.aimDirection);
        readBoolean("jumpPressed", command.intentions.jumpPressed);
        readBoolean("jumpHeld", command.intentions.jumpHeld);
        readBoolean("primaryAttackPressed", command.intentions.primaryAttackPressed);
        readBoolean("secondaryAttackPressed", command.intentions.secondaryAttackPressed);
        readClimbGrip("climbGrip", command.intentions.climbGrip);
        readBoolean("avoidLedges", command.intentions.avoidLedges);
        readOptionalVector("routeTo", command.routeTo);
        readOptionalVector("aimAt", command.aimAt);
        readBoolean("clearRoute", command.clearRoute);
        readBoolean("turnPatrol", command.turnPatrol);
        const sol::object useItem = table.get<sol::object>("useItem");
        if (useItem.valid() && useItem.get_type() != sol::type::lua_nil)
        {
            if (useItem.get_type() != sol::type::string)
            {
                throw std::invalid_argument("command.useItem must be an item name");
            }
            command.useItem = useItem.as<std::string>();
        }
        return command;
    }
}

// NOLINTEND(misc-include-cleaner)
