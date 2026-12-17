#include "advanced_platformer/inventory/item_id.hpp"
#include "advanced_platformer/inventory/item_use.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <variant>

#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/inventory/inventory.hpp"
#include "advanced_platformer/inventory/item.hpp"
#include "advanced_platformer/world/world.hpp"

namespace advanced_platformer
{
    bool hasAmmo(const World& world, const Actor& actor)
    {
        if (!actor.equippedWeapon.has_value() || !actor.inventory.has_value())
        {
            return false;
        }
        const ItemDefinition& weapon = world.itemDefinition(*actor.equippedWeapon);
        return weapon.ammo.has_value() && actor.inventory->count(*weapon.ammo) > 0;
    }

    void equipWeapon(const World& world, Actor& actor, ItemId weapon)
    {
        holsterWeapon(actor);
        actor.equippedWeapon = weapon;
        actor.primaryAttack = world.itemDefinition(weapon).weapon;
        const auto recoveryLeft = actor.gunRecoveryLeft.find(weapon);
        if (recoveryLeft == actor.gunRecoveryLeft.end())
        {
            return;
        }
        if (actor.primaryAttack.has_value())
        {
            if (auto* gun = std::get_if<RangedWeapon>(&*actor.primaryAttack))
            {
                gun->phase = RangedPhase::Recovery;
                gun->phaseTimeRemaining = recoveryLeft->second;
            }
        }
        actor.gunRecoveryLeft.erase(recoveryLeft);
    }

    void holsterWeapon(Actor& actor)
    {
        if (!actor.equippedWeapon.has_value())
        {
            return;
        }
        if (actor.primaryAttack.has_value())
        {
            if (const auto* gun = std::get_if<RangedWeapon>(&*actor.primaryAttack);
                gun != nullptr && gun->phase != RangedPhase::Ready)
            {
                actor.gunRecoveryLeft[*actor.equippedWeapon] =
                    gun->phaseTimeRemaining +
                    (gun->phase == RangedPhase::Shoot ? gun->recoveryDuration : 0.0F);
            }
        }
        actor.primaryAttack.reset();
        actor.equippedWeapon.reset();
    }

    namespace
    {
        bool toggleWeapon(const World& world, Actor& actor, ItemId weapon)
        {
            const ItemDefinition& definition = world.itemDefinition(weapon);
            const bool wasEquipped = actor.equippedWeapon == weapon;
            holsterWeapon(actor);
            if (wasEquipped || !actor.inventory.has_value() || !definition.ammo.has_value() ||
                actor.inventory->count(*definition.ammo) == 0)
            {
                return wasEquipped;
            }
            equipWeapon(world, actor, weapon);
            return true;
        }
    }

    bool useItem(World& world, ActorId id, std::size_t slot)
    {
        Actor* actor = world.findActor(id);
        if (actor == nullptr || actor->life != LifeState::Alive || !actor->inventory.has_value() ||
            slot >= actor->inventory->slots().size())
        {
            return false;
        }
        const auto& selected = actor->inventory->slots()[slot];
        if (!selected.has_value())
        {
            return false;
        }
        const ItemDefinition& definition = world.itemDefinition(selected->item);
        if (definition.weapon.has_value())
        {
            return toggleWeapon(world, *actor, selected->item);
        }
        switch (definition.effect)
        {
        case ItemEffect::None:
            return false;
        case ItemEffect::Heal:
            if (!actor->health.has_value() || actor->health->current >= actor->health->maximum)
            {
                return false;
            }
            actor->health->current +=
                std::min(definition.effectAmount, actor->health->maximum - actor->health->current);
            actor->inventory->removeFromSlot(slot, 1);
            return true;
        }
        return false;
    }
}
