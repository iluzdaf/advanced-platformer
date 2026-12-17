#pragma once

#include <cstddef>

#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/inventory/item_id.hpp"

namespace advanced_platformer
{
    struct Actor;
    class World;

    bool useItem(World& world, ActorId actor, std::size_t slot);
    bool hasAmmo(const World& world, const Actor& actor);
    void equipWeapon(const World& world, Actor& actor, ItemId weapon);
    void holsterWeapon(Actor& actor);
}
