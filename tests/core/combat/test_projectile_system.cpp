#include <catch2/catch_test_macros.hpp>

#include <stdexcept>

#include <glm/vec2.hpp>

#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/actor/lifecycle.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/combat/projectile_system.hpp"
#include "advanced_platformer/inventory/item_id.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "advanced_platformer/world/world.hpp"
#include "advanced_platformer/world/world_requests.hpp"
#include "support/actor_builder.hpp"
#include "support/actor_components.hpp"
#include "support/tile_map_builder.hpp"

namespace
{
    advanced_platformer::Actor makeActor(glm::vec2 topLeft, advanced_platformer::Team team)
    {
        return tests::ActorBuilder::sized({10.0F, 10.0F})
            .at(topLeft)
            .platforming()
            .withHealth(3, 3)
            .onTeam(team);
    }

    advanced_platformer::Projectile makeProjectile()
    {
        advanced_platformer::Projectile projectile;
        projectile.bounds = {{0.0F, 4.0F}, {2.0F, 2.0F}};
        projectile.velocity = {100.0F, 0.0F};
        projectile.damage = 1;
        projectile.lifetimeRemaining = 2.0F;
        projectile.team = advanced_platformer::Team::Player;
        projectile.sprite.region.size = projectile.bounds.size;
        return projectile;
    }

    advanced_platformer::TileMap emptyMap()
    {
        return tests::TileMapBuilder({"..........", "..........", ".........."});
    }

    advanced_platformer::TileMap mapWithTileInPath(tests::Tile tile)
    {
        return tests::TileMapBuilder({"...X......", "..........", ".........."}).where('X', tile);
    }
}

TEST_CASE("A projectile damages the earliest opposing actor and disappears", "[combat][projectile]")
{
    advanced_platformer::World world;
    const advanced_platformer::ActorId shooter =
        world.addActor(makeActor({0.0F, 20.0F}, advanced_platformer::Team::Player));
    const advanced_platformer::ActorId nearTarget =
        world.addActor(makeActor({30.0F, 0.0F}, advanced_platformer::Team::Enemy));
    const advanced_platformer::ActorId farTarget =
        world.addActor(makeActor({45.0F, 0.0F}, advanced_platformer::Team::Enemy));
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.owner = shooter;
    world.addProjectile(projectile);
    advanced_platformer::WorldRequests requests;

    advanced_platformer::TileMap map = emptyMap();
    advanced_platformer::updateProjectiles(map, world, requests, 0.5F);

    REQUIRE(tests::component<advanced_platformer::Health>(world, nearTarget).current == 3);
    REQUIRE(world.projectiles().size() == 1);
    REQUIRE(world.projectileBursts().empty());
    advanced_platformer::updateLifeState(world, requests, 0.0F);
    advanced_platformer::applyWorldRequests(world, requests);
    REQUIRE(tests::component<advanced_platformer::Health>(world, nearTarget).current == 2);
    REQUIRE(tests::actor(world, nearTarget).lastDamageSource == shooter);
    REQUIRE(tests::component<advanced_platformer::Health>(world, farTarget).current == 3);
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 1);
    REQUIRE(
        world.projectileBursts().front().cause ==
        advanced_platformer::ProjectileBurstCause::Impact);
    REQUIRE(world.projectileBursts().front().center == glm::vec2{29.0F, 5.0F});
    REQUIRE(world.projectileBursts().front().direction == glm::vec2{100.0F, 0.0F});
}

TEST_CASE(
    "A piercing projectile damages each opposing actor in its path once and stops at a tile",
    "[combat][projectile]")
{
    advanced_platformer::TileMap map =
        tests::TileMapBuilder({"......#...", "..........", ".........."});
    advanced_platformer::World world;
    const advanced_platformer::ActorId nearTarget =
        world.addActor(makeActor({30.0F, 0.0F}, advanced_platformer::Team::Enemy));
    const advanced_platformer::ActorId farTarget =
        world.addActor(makeActor({45.0F, 0.0F}, advanced_platformer::Team::Enemy));
    const advanced_platformer::ActorId beyondTile =
        world.addActor(makeActor({120.0F, 0.0F}, advanced_platformer::Team::Enemy));
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.pierces = true;
    world.addProjectile(projectile);

    for (int frame = 0; frame < 4; ++frame)
    {
        advanced_platformer::WorldRequests requests;
        advanced_platformer::updateProjectiles(map, world, requests, 0.25F);
        advanced_platformer::updateLifeState(world, requests, 0.0F);
        advanced_platformer::applyWorldRequests(world, requests);
    }

    REQUIRE(tests::component<advanced_platformer::Health>(world, nearTarget).current == 2);
    REQUIRE(tests::component<advanced_platformer::Health>(world, farTarget).current == 2);
    REQUIRE(tests::component<advanced_platformer::Health>(world, beyondTile).current == 3);
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 1);
    REQUIRE(world.projectileBursts().front().center == glm::vec2{95.0F, 5.0F});
}

TEST_CASE("An actor hit by a weapon's projectile remembers the weapon", "[combat][projectile]")
{
    constexpr advanced_platformer::ItemId Weapon = 7;
    advanced_platformer::World world;
    const advanced_platformer::ActorId shooter =
        world.addActor(makeActor({0.0F, 20.0F}, advanced_platformer::Team::Player));
    const advanced_platformer::ActorId target =
        world.addActor(makeActor({30.0F, 0.0F}, advanced_platformer::Team::Enemy));
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.owner = shooter;
    projectile.weapon = Weapon;
    world.addProjectile(projectile);
    advanced_platformer::WorldRequests requests;

    advanced_platformer::TileMap map = emptyMap();
    advanced_platformer::updateProjectiles(map, world, requests, 0.5F);
    advanced_platformer::updateLifeState(world, requests, 0.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(tests::actor(world, target).lastDamageSource == shooter);
    REQUIRE(tests::actor(world, target).lastDamageWeapon == Weapon);
}

TEST_CASE("A solid tile stops a projectile before an actor", "[combat][projectile]")
{
    advanced_platformer::TileMap map =
        tests::TileMapBuilder({"...#......", "..........", ".........."});
    advanced_platformer::World world;
    const advanced_platformer::ActorId target =
        world.addActor(makeActor({70.0F, 0.0F}, advanced_platformer::Team::Enemy));
    world.addProjectile(makeProjectile());
    advanced_platformer::WorldRequests requests;

    advanced_platformer::updateProjectiles(map, world, requests, 1.0F);
    advanced_platformer::updateLifeState(world, requests, 0.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(tests::component<advanced_platformer::Health>(world, target).current == 3);
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 1);
    REQUIRE(
        world.projectileBursts().front().cause ==
        advanced_platformer::ProjectileBurstCause::Impact);
    REQUIRE(world.projectileBursts().front().center == glm::vec2{47.0F, 5.0F});
}

TEST_CASE("Projectiles ignore their owner and actors on the same team", "[combat][projectile]")
{
    advanced_platformer::World world;
    const advanced_platformer::ActorId owner =
        world.addActor(makeActor({5.0F, 0.0F}, advanced_platformer::Team::Player));
    const advanced_platformer::ActorId teammate =
        world.addActor(makeActor({20.0F, 0.0F}, advanced_platformer::Team::Player));
    const advanced_platformer::ActorId enemy =
        world.addActor(makeActor({40.0F, 0.0F}, advanced_platformer::Team::Enemy));
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.owner = owner;
    world.addProjectile(projectile);
    advanced_platformer::WorldRequests requests;

    advanced_platformer::TileMap map = emptyMap();
    advanced_platformer::updateProjectiles(map, world, requests, 0.5F);
    advanced_platformer::updateLifeState(world, requests, 0.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(tests::component<advanced_platformer::Health>(world, owner).current == 3);
    REQUIRE(tests::component<advanced_platformer::Health>(world, teammate).current == 3);
    REQUIRE(tests::component<advanced_platformer::Health>(world, enemy).current == 2);
}

TEST_CASE("A projectile is removed when its lifetime expires", "[combat][projectile]")
{
    advanced_platformer::World world;
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.lifetimeRemaining = 0.1F;
    world.addProjectile(projectile);
    advanced_platformer::WorldRequests requests;

    advanced_platformer::TileMap map = emptyMap();
    advanced_platformer::updateProjectiles(map, world, requests, 0.1F);
    REQUIRE(world.projectiles().size() == 1);
    advanced_platformer::applyWorldRequests(world, requests);
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 1);
    REQUIRE(
        world.projectileBursts().front().cause ==
        advanced_platformer::ProjectileBurstCause::LifetimeExpired);
    REQUIRE(world.projectileBursts().front().center == glm::vec2{11.0F, 5.0F});
}

TEST_CASE("A projectile burst expires after its short feedback lifetime", "[combat][projectile]")
{
    advanced_platformer::World world;
    world.addActor(makeActor({30.0F, 0.0F}, advanced_platformer::Team::Enemy));
    world.addProjectile(makeProjectile());
    advanced_platformer::WorldRequests requests;

    advanced_platformer::TileMap map = emptyMap();
    advanced_platformer::updateProjectiles(map, world, requests, 0.5F);
    advanced_platformer::applyWorldRequests(world, requests);
    REQUIRE(world.projectileBursts().size() == 1);

    advanced_platformer::updateProjectileBursts(world, requests, 0.05F);
    advanced_platformer::applyWorldRequests(world, requests);
    REQUIRE(world.projectileBursts().size() == 1);

    advanced_platformer::updateProjectileBursts(world, requests, 0.05F);
    advanced_platformer::applyWorldRequests(world, requests);
    REQUIRE(world.projectileBursts().empty());
}

TEST_CASE("Separate projectile hits have no shared invulnerability", "[combat][projectile]")
{
    advanced_platformer::World world;
    const advanced_platformer::ActorId target =
        world.addActor(makeActor({30.0F, 0.0F}, advanced_platformer::Team::Enemy));
    world.addProjectile(makeProjectile());
    world.addProjectile(makeProjectile());
    advanced_platformer::WorldRequests requests;

    advanced_platformer::TileMap map = emptyMap();
    advanced_platformer::updateProjectiles(map, world, requests, 0.5F);
    advanced_platformer::updateLifeState(world, requests, 0.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(tests::component<advanced_platformer::Health>(world, target).current == 1);
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 2);
}

TEST_CASE("Projectile updates reject invalid timing", "[combat][projectile]")
{
    advanced_platformer::World world;
    advanced_platformer::WorldRequests requests;
    advanced_platformer::TileMap map = emptyMap();
    REQUIRE_THROWS_AS(
        advanced_platformer::updateProjectiles(map, world, requests, -0.1F), std::invalid_argument);
    REQUIRE_THROWS_AS(
        advanced_platformer::updateProjectileBursts(world, requests, -0.1F), std::invalid_argument);
}

TEST_CASE("A projectile that breaks tiles clears the glass it stops at", "[combat][projectile]")
{
    advanced_platformer::TileMap map =
        mapWithTileInPath(tests::Tile().blocksMovement().breaksInto('.'));
    advanced_platformer::World world;
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.breaksTiles = true;
    world.addProjectile(projectile);
    advanced_platformer::WorldRequests requests;

    REQUIRE(map.blocksMovement({3, 0}));
    advanced_platformer::updateProjectiles(map, world, requests, 1.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(map.tileAt({3, 0}) == 0);
    REQUIRE_FALSE(map.blocksMovement({3, 0}));
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 1);
}

TEST_CASE("A projectile without the flag stops at glass and leaves it", "[combat][projectile]")
{
    advanced_platformer::TileMap map =
        mapWithTileInPath(tests::Tile().blocksMovement().breaksInto('.'));
    advanced_platformer::World world;
    world.addProjectile(makeProjectile());
    advanced_platformer::WorldRequests requests;

    advanced_platformer::updateProjectiles(map, world, requests, 1.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(map.tileAt({3, 0}) == 1);
    REQUIRE(map.blocksMovement({3, 0}));
    REQUIRE(world.projectiles().empty());
}

TEST_CASE("Breaking projectiles leave unbreakable tiles standing", "[combat][projectile]")
{
    advanced_platformer::TileMap map =
        mapWithTileInPath(tests::Tile().blocksMovement().blocksSight());
    advanced_platformer::World world;
    advanced_platformer::Projectile projectile = makeProjectile();
    projectile.breaksTiles = true;
    world.addProjectile(projectile);
    advanced_platformer::WorldRequests requests;

    advanced_platformer::updateProjectiles(map, world, requests, 1.0F);
    advanced_platformer::applyWorldRequests(world, requests);

    REQUIRE(map.tileAt({3, 0}) == 1);
    REQUIRE(map.blocksMovement({3, 0}));
}

TEST_CASE("One shot cannot open a hole for another in the same frame", "[combat][projectile]")
{
    advanced_platformer::TileMap map =
        mapWithTileInPath(tests::Tile().blocksMovement().breaksInto('.'));
    advanced_platformer::World world;
    advanced_platformer::Projectile shot = makeProjectile();
    shot.breaksTiles = true;
    world.addProjectile(shot);
    world.addProjectile(shot);
    advanced_platformer::WorldRequests requests;

    advanced_platformer::updateProjectiles(map, world, requests, 1.0F);

    for (const advanced_platformer::Projectile& projectile : world.projectiles())
    {
        REQUIRE(projectile.bounds.topLeft.x < 48.0F);
    }
    REQUIRE(map.tileAt({3, 0}) == 0);

    advanced_platformer::applyWorldRequests(world, requests);
    REQUIRE(world.projectiles().empty());
    REQUIRE(world.projectileBursts().size() == 2);
}
