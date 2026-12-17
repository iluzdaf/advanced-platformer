#pragma once

#include <optional>
#include <string>

#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/inventory/item_id.hpp"
#include "advanced_platformer/render/sprite.hpp"

namespace advanced_platformer
{
    enum class ItemEffect
    {
        None,
        Heal
    };

    struct ItemDefinition
    {
        ItemId id = 0;
        std::string name;
        Sprite icon;
        int maximumStack = 1;
        ItemEffect effect = ItemEffect::None;
        int effectAmount = 0;
        std::optional<RangedWeapon> weapon = std::nullopt;
        std::optional<ItemId> ammo = std::nullopt;
    };

    struct ItemStack
    {
        ItemId item = 0;
        int quantity = 1;
    };

    void validateItemDefinition(const ItemDefinition& definition);
}
