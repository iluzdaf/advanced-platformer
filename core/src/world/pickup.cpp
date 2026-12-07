#include "advanced_platformer/world/pickup.hpp"

#include <cstddef>
#include <stdexcept>
#include <vector>

#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/inventory/inventory.hpp"
#include "advanced_platformer/inventory/item.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/validation.hpp"
#include "advanced_platformer/physics/body.hpp"
#include "advanced_platformer/world/world.hpp"
#include "advanced_platformer/world/world_requests.hpp"

namespace advanced_platformer
{
    void validatePickup(const Pickup& pickup)
    {
        if (!advanced_platformer::isFinite(pickup.body.bounds.topLeft) ||
            !advanced_platformer::isFinite(pickup.body.bounds.size) ||
            !advanced_platformer::isFinite(pickup.body.velocity) ||
            pickup.body.bounds.size.x <= 0.0F || pickup.body.bounds.size.y <= 0.0F)
        {
            throw std::invalid_argument("Pickups require a finite body with positive-sized bounds");
        }
        if (pickup.stack.quantity <= 0)
        {
            throw std::invalid_argument("Pickups require a positive quantity");
        }
        if (pickup.ammo < 0)
        {
            throw std::invalid_argument("A pickup's ammo cannot be negative");
        }
    }

    void World::addPickup(Pickup pickup)
    {
        validatePickup(pickup);
        const ItemDefinition& item = itemDefinition(pickup.stack.item);
        if (pickup.ammo > 0 && !item.ammo.has_value())
        {
            throw std::invalid_argument("Only a gun pickup carries ammo");
        }
        pickupStorage.push_back(pickup);
    }

    const std::vector<Pickup>& World::pickups() const
    {
        return pickupStorage;
    }

    std::vector<Pickup>& World::pickups()
    {
        return pickupStorage;
    }

    void World::collectPickup(std::size_t index)
    {
        Actor* player = findActor(playerId());
        if (index >= pickupStorage.size() || player == nullptr ||
            player->life != LifeState::Alive || !player->inventory.has_value())
        {
            return;
        }
        Pickup& pickup = pickupStorage[index];
        const ItemDefinition& item = itemDefinition(pickup.stack.item);
        if (item.weapon.has_value() && player->inventory->count(item.id) > 0)
        {
            if (pickup.ammo > 0 && item.ammo.has_value())
            {
                pickup.ammo =
                    player->inventory->add(itemDefinition(*item.ammo), pickup.ammo).remaining;
                if (pickup.ammo == 0)
                {
                    pickupStorage.erase(pickupStorage.begin() + static_cast<std::ptrdiff_t>(index));
                }
            }
            return;
        }
        const AddItemResult result = player->inventory->add(item, pickup.stack.quantity);
        pickup.stack.quantity = result.remaining;
        if (result.remaining == 0)
        {
            if (pickup.ammo > 0 && item.ammo.has_value())
            {
                player->inventory->add(itemDefinition(*item.ammo), pickup.ammo);
            }
            pickupStorage.erase(pickupStorage.begin() + static_cast<std::ptrdiff_t>(index));
        }
    }

    void updatePickupMovement(const TileMap& map, World& world, float deltaTime)
    {
        requireSeconds(deltaTime, "Pickup movement time step");
        for (Pickup& pickup : world.pickups())
        {
            applyGravity(pickup.body, DefaultGravity, DefaultMaximumFallSpeed, deltaTime);
            moveBody(map, pickup.body, deltaTime);
        }
    }

    void updatePickups(const World& world, WorldRequests& requests)
    {
        const Actor* player = world.findActor(world.playerId());
        if (player == nullptr || player->life != LifeState::Alive || !player->inventory.has_value())
        {
            return;
        }
        for (std::size_t index = 0; index < world.pickups().size(); ++index)
        {
            if (overlaps(player->body.bounds, world.pickups()[index].body.bounds))
            {
                requests.collectPickup(index);
            }
        }
    }
}
