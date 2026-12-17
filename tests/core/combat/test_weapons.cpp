#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

#include <glm/vec2.hpp>

#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/combat/attack.hpp"
#include "advanced_platformer/combat/attack_system.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/inventory/inventory.hpp"
#include "advanced_platformer/inventory/item.hpp"
#include "advanced_platformer/inventory/item_use.hpp"
#include "advanced_platformer/world/world.hpp"
#include "advanced_platformer/world/world_requests.hpp"
#include "support/actor_builder.hpp"
#include "support/actor_components.hpp"
#include "support/add_player.hpp"
#include "support/require_near.hpp"

namespace
{
    constexpr int GunId = 1;
    constexpr int ShellsId = 2;

    advanced_platformer::RangedWeapon spreadGun()
    {
        advanced_platformer::RangedWeapon gun;
        gun.projectilesPerShot = 5;
        gun.spreadDegrees = 40.0F;
        return gun;
    }

    advanced_platformer::World makeWorld(int shells)
    {
        advanced_platformer::World world(
            {{.id = GunId,
              .name = "Spread gun",
              .maximumStack = 1,
              .weapon = spreadGun(),
              .ammo = ShellsId},
             {.id = ShellsId, .name = "Shells", .maximumStack = 24}});
        advanced_platformer::Inventory bag(3);
        bag.add(world.itemDefinition(GunId), 1);
        if (shells > 0)
        {
            bag.add(world.itemDefinition(ShellsId), shells);
        }
        tests::addPlayer(
            world,
            tests::ActorBuilder::sized({12.0F, 12.0F})
                .atFeet({40.0F, 40.0F})
                .platforming()
                .withHealth(3, 3)
                .onTeam(advanced_platformer::Team::Player)
                .withInventory(bag));
        return world;
    }

    int shotsPerPrimary(advanced_platformer::World& world)
    {
        const std::optional<advanced_platformer::Attack>& primary =
            tests::player(world).primaryAttack;
        if (!primary.has_value())
        {
            return 0;
        }
        return std::get<advanced_platformer::RangedWeapon>(*primary).projectilesPerShot;
    }

    void step(advanced_platformer::World& world, bool pressed, float deltaTime)
    {
        tests::player(world).intentions.aimDirection = {1.0F, 0.0F};
        tests::player(world).intentions.primaryAttackPressed = pressed;
        advanced_platformer::WorldRequests requests;
        advanced_platformer::updateAttacks(world, requests, deltaTime);
        advanced_platformer::applyWorldRequests(world, requests);
    }

    void pullTrigger(advanced_platformer::World& world)
    {
        step(world, true, 0.01F);
        step(world, false, 1.0F);
    }

    void drawGun(advanced_platformer::World& world)
    {
        REQUIRE(advanced_platformer::useItem(world, world.playerId(), 0));
        step(world, false, 1.0F);
    }
}

TEST_CASE(
    "Using a gun from the bag equips it, and using it again leaves the primary attack empty",
    "[combat][weapon][inventory]")
{
    advanced_platformer::World world = makeWorld(4);

    REQUIRE(advanced_platformer::useItem(world, world.playerId(), 0));
    REQUIRE(tests::player(world).equippedWeapon.has_value());
    REQUIRE(tests::player(world).equippedWeapon == GunId);
    REQUIRE(shotsPerPrimary(world) == 5);

    REQUIRE(advanced_platformer::useItem(world, world.playerId(), 0));
    REQUIRE_FALSE(tests::player(world).equippedWeapon.has_value());
    REQUIRE(shotsPerPrimary(world) == 0);
}

TEST_CASE(
    "Each shot of a gun spends one ammo, and the gun is put away when the ammo runs out",
    "[combat][weapon][inventory]")
{
    advanced_platformer::World world = makeWorld(2);
    drawGun(world);

    pullTrigger(world);
    REQUIRE(world.projectiles().size() == 5);
    REQUIRE(
        tests::component<advanced_platformer::Inventory>(tests::player(world)).count(ShellsId) ==
        1);
    REQUIRE(tests::player(world).equippedWeapon.has_value());

    pullTrigger(world);
    REQUIRE(
        tests::component<advanced_platformer::Inventory>(tests::player(world)).count(ShellsId) ==
        0);
    REQUIRE_FALSE(tests::player(world).equippedWeapon.has_value());
    REQUIRE(shotsPerPrimary(world) == 0);
    REQUIRE(
        tests::component<advanced_platformer::Inventory>(tests::player(world)).count(GunId) == 1);
}

TEST_CASE(
    "A gun put away mid-recovery keeps its recovery, so drawing it again skips nothing",
    "[combat][weapon][inventory]")
{
    advanced_platformer::World world = makeWorld(3);
    REQUIRE(advanced_platformer::useItem(world, world.playerId(), 0));
    step(world, true, 0.01F);
    REQUIRE(world.projectiles().size() == 5);

    REQUIRE(advanced_platformer::useItem(world, world.playerId(), 0));
    REQUIRE(advanced_platformer::useItem(world, world.playerId(), 0));
    step(world, true, 0.01F);
    REQUIRE(world.projectiles().size() == 5);

    step(world, false, 1.0F);
    step(world, true, 0.01F);
    REQUIRE(world.projectiles().size() == 10);
}

TEST_CASE("A gun without its ammo in the bag cannot be equipped", "[combat][weapon][inventory]")
{
    advanced_platformer::World world = makeWorld(0);

    REQUIRE_FALSE(advanced_platformer::useItem(world, world.playerId(), 0));
    REQUIRE_FALSE(tests::player(world).equippedWeapon.has_value());
    REQUIRE(shotsPerPrimary(world) == 0);
}

TEST_CASE("Every projectile of a gun's shot names the gun that fired it", "[combat][weapon]")
{
    advanced_platformer::World world = makeWorld(1);
    drawGun(world);

    pullTrigger(world);

    REQUIRE(world.projectiles().size() == 5);
    for (const advanced_platformer::Projectile& projectile : world.projectiles())
    {
        REQUIRE(projectile.weapon == GunId);
    }
}

TEST_CASE("A spread shot fans its projectiles evenly across the spread", "[combat][weapon]")
{
    advanced_platformer::World world = makeWorld(1);
    drawGun(world);

    pullTrigger(world);

    std::vector<float> angles;
    for (const advanced_platformer::Projectile& projectile : world.projectiles())
    {
        angles.push_back(std::atan2(projectile.velocity.y, projectile.velocity.x));
    }
    REQUIRE(angles.size() == 5);
    const float step = 10.0F * std::numbers::pi_v<float> / 180.0F;
    for (std::size_t index = 0; index < angles.size(); ++index)
    {
        REQUIRE_NEAR(angles[index], step * (static_cast<float>(index) - 2.0F));
    }
}

TEST_CASE("A weapon item needs another item as its ammo", "[combat][weapon][validation]")
{
    advanced_platformer::ItemDefinition gun{
        .id = GunId, .name = "Gun", .maximumStack = 1, .weapon = spreadGun(), .ammo = ShellsId};
    REQUIRE_NOTHROW(advanced_platformer::validateItemDefinition(gun));

    SECTION("No ammo")
    {
        gun.ammo.reset();
    }
    SECTION("Ammo without a weapon")
    {
        gun.weapon.reset();
    }
    SECTION("Its own ammo")
    {
        gun.ammo = GunId;
    }
    SECTION("Another effect")
    {
        gun.effect = advanced_platformer::ItemEffect::Heal;
        gun.effectAmount = 1;
    }
    SECTION("No projectiles per shot")
    {
        advanced_platformer::RangedWeapon weapon = spreadGun();
        weapon.projectilesPerShot = 0;
        gun.weapon = weapon;
    }
    SECTION("A spread of half a turn")
    {
        advanced_platformer::RangedWeapon weapon = spreadGun();
        weapon.spreadDegrees = 180.0F;
        gun.weapon = weapon;
    }
    REQUIRE_THROWS_AS(advanced_platformer::validateItemDefinition(gun), std::invalid_argument);
}
