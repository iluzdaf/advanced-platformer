#include <catch2/catch_test_macros.hpp>

#include <stdexcept>

#include "advanced_platformer/movement/platformer_movement.hpp"
#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/actor/actor_system.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/npc/npc.hpp"
#include "advanced_platformer/npc/npc_senses.hpp"
#include "advanced_platformer/npc/npc_state_machine.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "advanced_platformer/world/world.hpp"
#include "support/require_near.hpp"
#include "support/actor_builder.hpp"
#include "support/actor_components.hpp"
#include "support/tile_map_builder.hpp"
#include "support/add_player.hpp"
#include "support/fixed_step.hpp"

using tests::actor;

namespace
{
    tests::ActorBuilder makePlayer(glm::vec2 feet)
    {
        return tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet(feet)
            .platforming()
            .onTeam(advanced_platformer::Team::Player);
    }

    tests::ActorBuilder makeNpc(glm::vec2 feet)
    {
        return tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet(feet)
            .flying(20.0F)
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({64.0F, 1.0F});
    }

    bool sees(
        const advanced_platformer::TileMap& map,
        const advanced_platformer::Aabb& observer,
        const advanced_platformer::Aabb& target,
        advanced_platformer::NpcSenses senses = {64.0F, 1.0F})
    {
        advanced_platformer::World world;
        tests::addPlayer(
            world,
            tests::ActorBuilder::sized(target.size)
                .atFeet(advanced_platformer::feetOf(target))
                .platforming()
                .onTeam(advanced_platformer::Team::Player));
        const advanced_platformer::ActorId npcId = world.addActor(
            tests::ActorBuilder::sized(observer.size)
                .atFeet(advanced_platformer::feetOf(observer))
                .flying(20.0F)
                .onTeam(advanced_platformer::Team::Enemy)
                .thinking(senses));
        advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
        return tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible;
    }
}

TEST_CASE("NPC sight observes distance and solid tiles", "[npc][senses]")
{
    const advanced_platformer::TileMap clear =
        tests::TileMapBuilder({".....", ".....", ".....", "#####"});
    const advanced_platformer::TileMap blocked =
        tests::TileMapBuilder({".....", "..x..", ".....", "#####"})
            .where('x', tests::Tile().blocksSight());
    const advanced_platformer::Aabb observer{{8.0F, 16.0F}, {12.0F, 12.0F}};
    const advanced_platformer::Aabb target{{56.0F, 16.0F}, {12.0F, 12.0F}};

    REQUIRE(sees(clear, observer, target));
    REQUIRE_FALSE(sees(blocked, observer, target));
    REQUIRE_FALSE(sees(clear, observer, target, {32.0F, 1.0F}));
}

TEST_CASE("An NPC sees the nearest living opponent, whichever actor it is", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"..........", "..........", "..........", "##########"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({72.0F, 47.0F}));
    const auto allyId = world.addActor(makePlayer({40.0F, 47.0F}));
    const auto npcId = world.addActor(makeNpc({8.0F, 47.0F}));

    advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == allyId);

    actor(world, allyId).life = advanced_platformer::LifeState::Dying;
    advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
}

TEST_CASE("An NPC never targets its own team or a neutral actor", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"..........", "..........", "..........", "##########"});
    advanced_platformer::World world;
    tests::addPlayer(world, makePlayer({88.0F, 47.0F}));
    world.addActor(makeNpc({40.0F, 47.0F}));
    world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 47.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Neutral));
    const auto npcId = world.addActor(makeNpc({8.0F, 47.0F}));

    advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());
}

TEST_CASE("An NPC hears an opponent that is not the player", "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "..x.....", "..x.....", "########"})
            .where('x', tests::Tile().blocksSight());
    advanced_platformer::World world;
    const auto allyId = world.addActor(makePlayer({56.0F, 47.0F}));
    const auto npcId = world.addActor(makeNpc({8.0F, 47.0F}));
    world.recordEvent(
        {allyId, {56.0F, 47.0F}, advanced_platformer::WorldEventKind::Shot, {0.0F, 0.0F}});

    advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == allyId);
}

TEST_CASE("A landing is heard once by a ground NPC on the same run", "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "........", "........", "########"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({72.0F, 47.0F}));
    const auto npcId = world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 48.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({64.0F, 1.0F}));
    tests::component<advanced_platformer::PlatformerMovement>(actor(world, playerId)).grounded =
        false;
    actor(world, playerId).body.velocity.y = 40.0F;
    advanced_platformer::updateActorMovement(map, world, 0.1F);
    REQUIRE(
        tests::component<advanced_platformer::PlatformerMovement>(actor(world, playerId)).grounded);

    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
}

TEST_CASE("Perception refreshes without clearing brain memory or machine state", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"............", "............", "...c........", "############"})
            .where('c', tests::Tile().blocksSight());
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({72.0F, 48.0F}));
    const auto npcId = world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 48.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({64.0F, 1.0F}));
    tests::component<advanced_platformer::PlatformerMovement>(actor(world, npcId)).grounded = true;
    tests::component<advanced_platformer::NpcMachine>(world, npcId).stateElapsed = 0.25F;
    world.recordEvent({playerId, {72.0F, 48.0F}, advanced_platformer::WorldEventKind::Landing});

    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    const auto rememberedFeet =
        tests::component<advanced_platformer::NpcBrain>(world, npcId).lastKnownTargetFeet;
    const float memoryRemaining =
        tests::component<advanced_platformer::NpcBrain>(world, npcId).targetMemoryRemaining;

    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).lastKnownTargetFeet ==
        rememberedFeet);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).targetMemoryRemaining,
        memoryRemaining - 0.1F);
    REQUIRE(
        advanced_platformer::activeNpcMachineState(
            tests::component<advanced_platformer::NpcMachine>(world, npcId))
            .name == "idle");
    REQUIRE(tests::component<advanced_platformer::NpcMachine>(world, npcId).stateElapsed == 0.25F);
}

TEST_CASE("A landing across a broken run is not heard", "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "........", "........", "###..###"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({104.0F, 48.0F}));
    const auto npcId = world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 48.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({128.0F, 1.0F}));
    tests::component<advanced_platformer::PlatformerMovement>(actor(world, npcId)).grounded = true;
    world.recordEvent({playerId, {104.0F, 48.0F}, advanced_platformer::WorldEventKind::Landing});
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
}

TEST_CASE("A shot is heard once by a ground NPC on the same run", "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"............", "............", "............", "############"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({72.0F, 48.0F}));
    const auto npcId = world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 48.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({64.0F, 1.0F}));
    tests::component<advanced_platformer::PlatformerMovement>(actor(world, npcId)).grounded = true;
    world.recordEvent({playerId, {72.0F, 48.0F}, advanced_platformer::WorldEventKind::Shot});

    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardShot);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardShot);
}

TEST_CASE(
    "A shot across a broken run is remembered but not heard as a shot",
    "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "........", "........", "###..###"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({104.0F, 48.0F}));
    const auto npcId = world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 48.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({128.0F, 1.0F}));
    tests::component<advanced_platformer::PlatformerMovement>(actor(world, npcId)).grounded = true;
    world.recordEvent({playerId, {104.0F, 48.0F}, advanced_platformer::WorldEventKind::Shot});
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardShot);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
}

TEST_CASE(
    "A hit reveals a living attacker beyond notice distance and through walls",
    "[npc][senses][hit]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"............", "......#.....", "............"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({168.0F, 32.0F}));
    const auto npcId = world.addActor(makeNpc({24.0F, 32.0F}));
    actor(world, npcId).lastDamageTimeSeconds = 0.0;
    actor(world, npcId).lastDamageSource = playerId;

    advanced_platformer::updateNpcSenses(map, world, 0.1F);

    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).recentlyHit);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    const auto& brain = tests::component<advanced_platformer::NpcBrain>(world, npcId);
    REQUIRE(brain.target == playerId);
    REQUIRE(brain.lastKnownTargetFeet == glm::vec2{168.0F, 32.0F});
}

TEST_CASE("A hit is felt for 2 seconds", "[npc][senses][hit]")
{
    const advanced_platformer::TileMap map = tests::TileMapBuilder({"............"});
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({168.0F, 16.0F}));
    const auto npcId = world.addActor(makeNpc({24.0F, 16.0F}));
    actor(world, npcId).lastDamageTimeSeconds = 0.0;
    actor(world, npcId).lastDamageSource = playerId;

    world.advanceSimulationTime(1.9F);
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).recentlyHit);

    world.advanceSimulationTime(0.1F);
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).recentlyHit);
}

TEST_CASE("A hit with no living opponent behind it reveals no one", "[npc][senses][hit]")
{
    const advanced_platformer::TileMap map = tests::TileMapBuilder({"............"});
    advanced_platformer::World world;
    const auto allyId = world.addActor(makeNpc({168.0F, 16.0F}));
    const auto npcId = world.addActor(makeNpc({24.0F, 16.0F}));
    actor(world, npcId).lastDamageTimeSeconds = 0.0;
    SECTION("Without a source")
    {
    }
    SECTION("From an ally")
    {
        actor(world, npcId).lastDamageSource = allyId;
    }

    advanced_platformer::updateNpcSenses(map, world, 0.1F);

    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).recentlyHit);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());
}

TEST_CASE("Sight-blocking cover hides whoever stands in it", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({".....", "c....", "....."}).where('c', tests::Tile().blocksSight());
    const advanced_platformer::Aabb inCover{{2.0F, 18.0F}, {12.0F, 12.0F}};
    const advanced_platformer::Aabb inOpen{{50.0F, 18.0F}, {12.0F, 12.0F}};

    REQUIRE_FALSE(sees(map, inOpen, inCover));
    REQUIRE(sees(map, inCover, inOpen));
}

TEST_CASE("Actors in one patch of sight-blocking cover see each other", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({".....", "ccc..", "....."}).where('c', tests::Tile().blocksSight());
    const advanced_platformer::Aabb first{{2.0F, 18.0F}, {12.0F, 12.0F}};
    const advanced_platformer::Aabb second{{34.0F, 18.0F}, {12.0F, 12.0F}};

    REQUIRE(sees(map, first, second));
    REQUIRE(sees(map, second, first));
}

TEST_CASE("Actors at the same position in sight-blocking cover see each other", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({".....", "c....", "....."}).where('c', tests::Tile().blocksSight());
    const advanced_platformer::Aabb inCover{{2.0F, 18.0F}, {12.0F, 12.0F}};

    REQUIRE(sees(map, inCover, inCover));
}

TEST_CASE("Actors in separate patches of sight-blocking cover are hidden", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({".....", "c.c..", "....."}).where('c', tests::Tile().blocksSight());
    const advanced_platformer::Aabb first{{2.0F, 18.0F}, {12.0F, 12.0F}};
    const advanced_platformer::Aabb second{{34.0F, 18.0F}, {12.0F, 12.0F}};

    REQUIRE_FALSE(sees(map, first, second));
    REQUIRE_FALSE(sees(map, second, first));
}

TEST_CASE("Only sight-blocking tiles block sight between actors in the open", "[npc][senses]")
{
    const advanced_platformer::TileMap covered =
        tests::TileMapBuilder({"...", ".c.", "..."}).where('c', tests::Tile().blocksSight());
    const advanced_platformer::TileMap windowed =
        tests::TileMapBuilder({"...", ".w.", "..."}).where('w', tests::Tile().blocksMovement());
    const advanced_platformer::Aabb left{{2.0F, 18.0F}, {12.0F, 12.0F}};
    const advanced_platformer::Aabb right{{34.0F, 18.0F}, {12.0F, 12.0F}};

    REQUIRE_FALSE(sees(covered, left, right));
    REQUIRE_FALSE(sees(covered, right, left));
    REQUIRE(sees(windowed, left, right));
    REQUIRE(sees(windowed, right, left));
}

TEST_CASE("NPC target memory expires and rejects a dead player", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"............", "............", "............", "############"});
    advanced_platformer::World world;
    const advanced_platformer::ActorId playerId =
        tests::addPlayer(world, makePlayer({38.0F, 28.0F}));
    const advanced_platformer::ActorId npcId = world.addActor(makeNpc({22.0F, 28.0F}));

    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);

    advanced_platformer::moveFeetTo(actor(world, playerId).body.bounds, {166.0F, 28.0F});
    advanced_platformer::updateNpcSenses(map, world, 0.4F);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).targetMemoryRemaining, 0.6F);

    advanced_platformer::updateNpcSenses(map, world, 0.7F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());

    advanced_platformer::moveFeetTo(actor(world, playerId).body.bounds, {38.0F, 28.0F});
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    actor(world, playerId).life = advanced_platformer::LifeState::Dying;
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());
}

TEST_CASE("An NPC remembers where it heard a hidden player shoot", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "..c.....", "........"})
            .where('c', tests::Tile().blocksSight());
    advanced_platformer::World world;
    const advanced_platformer::ActorId playerId = tests::addPlayer(
        world, makePlayer({40.0F, 30.0F}).withPrimary(advanced_platformer::RangedWeapon{}));
    const advanced_platformer::ActorId npcId = world.addActor(makeNpc({8.0F, 30.0F}));
    const glm::vec2 shotFeet{40.0F, 30.0F};
    const auto secondNpc = world.addActor(makeNpc({16.0F, 30.0F}));

    tests::component<advanced_platformer::RangedWeapon>(world, playerId).lastFiredTimeSeconds =
        world.simulationTimeSeconds();
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());

    world.recordEvent(
        {playerId,
         advanced_platformer::feetOf(actor(world, playerId).body.bounds),
         advanced_platformer::WorldEventKind::Shot});
    advanced_platformer::moveFeetTo(actor(world, playerId).body.bounds, {118.0F, 30.0F});
    world.advanceSimulationTime(0.5F);
    advanced_platformer::updateNpcSenses(map, world, 0.01F);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).lastKnownTargetFeet ==
        shotFeet);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).targetMemoryRemaining, 1.0F);
    REQUIRE(
        tests::component<advanced_platformer::NpcBrain>(world, secondNpc).lastKnownTargetFeet ==
        shotFeet);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, secondNpc).targetMemoryRemaining,
        1.0F);
    REQUIRE_FALSE(
        tests::component<advanced_platformer::NpcPerception>(world, secondNpc).heardLanding);

    advanced_platformer::moveFeetTo(actor(world, playerId).body.bounds, {118.0F, 30.0F});
    world.advanceSimulationTime(0.4F);
    advanced_platformer::updateNpcSenses(map, world, 0.4F);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).lastKnownTargetFeet ==
        shotFeet);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).targetMemoryRemaining, 0.6F);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, secondNpc).targetMemoryRemaining,
        0.6F);
}

TEST_CASE("An NPC hears a shot through a wall", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({".....", "..x..", "....."}).where('x', tests::Tile().blocksSight());
    advanced_platformer::World world;
    const advanced_platformer::ActorId playerId = tests::addPlayer(
        world, makePlayer({56.0F, 30.0F}).withPrimary(advanced_platformer::RangedWeapon{}));
    const advanced_platformer::ActorId npcId = world.addActor(makeNpc({8.0F, 30.0F}));

    world.recordEvent(
        {playerId,
         advanced_platformer::feetOf(actor(world, playerId).body.bounds),
         advanced_platformer::WorldEventKind::Shot});
    world.advanceSimulationTime(0.1F);
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).lastKnownTargetFeet ==
        glm::vec2{56.0F, 30.0F});
}

TEST_CASE("An NPC does not hear a shot beyond its notice distance", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"..........", "..........", ".........."});
    advanced_platformer::World world;
    const advanced_platformer::ActorId playerId = tests::addPlayer(
        world, makePlayer({104.0F, 30.0F}).withPrimary(advanced_platformer::RangedWeapon{}));
    const advanced_platformer::ActorId npcId = world.addActor(makeNpc({8.0F, 30.0F}));

    world.recordEvent(
        {playerId,
         advanced_platformer::feetOf(actor(world, playerId).body.bounds),
         advanced_platformer::WorldEventKind::Shot});
    world.advanceSimulationTime(0.1F);
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());
}

TEST_CASE("A noise batch preserves landing facts alongside shots", "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "........", "...c....", "########"})
            .where('c', tests::Tile().blocksSight());
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({72.0F, 48.0F}));
    const auto npcId = world.addActor(
        tests::ActorBuilder::sized({12.0F, 12.0F})
            .atFeet({24.0F, 48.0F})
            .platforming()
            .onTeam(advanced_platformer::Team::Enemy)
            .thinking({96.0F, 1.0F}));
    tests::component<advanced_platformer::PlatformerMovement>(actor(world, npcId)).grounded = true;
    world.recordEvent({playerId, {72.0F, 48.0F}, advanced_platformer::WorldEventKind::Landing});
    world.recordEvent({playerId, {80.0F, 48.0F}, advanced_platformer::WorldEventKind::Shot});

    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardShot);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).lastKnownTargetFeet ==
        glm::vec2{80.0F, 48.0F});
    advanced_platformer::updateNpcSenses(map, world, 0.1F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardLanding);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).heardShot);
    REQUIRE_NEAR(
        tests::component<advanced_platformer::NpcBrain>(world, npcId).targetMemoryRemaining, 0.9F);
}

TEST_CASE(
    "Sensing discards unheard noise rather than leaving it for future NPCs",
    "[npc][senses][noise]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "..c.....", "........"})
            .where('c', tests::Tile().blocksSight());
    advanced_platformer::World world;
    const auto playerId = tests::addPlayer(world, makePlayer({40.0F, 30.0F}));
    world.recordEvent({playerId, {40.0F, 30.0F}, advanced_platformer::WorldEventKind::Shot});
    advanced_platformer::updateNpcSenses(map, world, 0.0F);
    const auto npcId = world.addActor(makeNpc({8.0F, 30.0F}));
    advanced_platformer::updateNpcSenses(map, world, 0.0F);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target.has_value());
}

TEST_CASE("An NPC sees into cover only from within its patch and notice distance", "[npc][senses]")
{
    const advanced_platformer::TileMap map =
        tests::TileMapBuilder({"............", "...ccccccc..", "............"})
            .where('c', tests::Tile().blocksSight());
    advanced_platformer::World world;
    tests::addPlayer(world, makePlayer({56.0F, 30.0F}));
    const advanced_platformer::ActorId outside = world.addActor(makeNpc({8.0F, 30.0F}));
    const advanced_platformer::ActorId distant = world.addActor(makeNpc({152.0F, 30.0F}));
    const advanced_platformer::ActorId nearby = world.addActor(makeNpc({88.0F, 30.0F}));
    const auto sensed = [&](advanced_platformer::ActorId npc)
    { return tests::component<advanced_platformer::NpcPerception>(world, npc).targetVisible; };

    advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
    REQUIRE_FALSE(sensed(outside));
    REQUIRE_FALSE(sensed(distant));
    REQUIRE(sensed(nearby));

    actor(world, nearby).life = advanced_platformer::LifeState::Dying;
    advanced_platformer::updateNpcSenses(map, world, tests::FixedStepSeconds);
    REQUIRE_FALSE(sensed(nearby));
}

TEST_CASE("NPC senses reject invalid timing and sensing ranges", "[npc][validation]")
{
    const advanced_platformer::TileMap map = tests::TileMapBuilder({"...", "...", "###"});
    const advanced_platformer::Aabb bounds{{16.0F, 16.0F}, {8.0F, 8.0F}};
    advanced_platformer::World world;

    REQUIRE_THROWS_AS(sees(map, bounds, bounds, {-1.0F, 1.0F}), std::invalid_argument);
    REQUIRE_THROWS_AS(
        advanced_platformer::updateNpcSenses(map, world, -0.1F), std::invalid_argument);
}

TEST_CASE("A brain's living target is the remembered actor while it is alive", "[npc][senses]")
{
    advanced_platformer::World world;
    const advanced_platformer::ActorId playerId =
        tests::addPlayer(world, makePlayer({38.0F, 28.0F}));
    advanced_platformer::NpcBrain brain;
    REQUIRE(advanced_platformer::livingTarget(world, brain) == nullptr);

    brain.target = playerId;
    REQUIRE(advanced_platformer::livingTarget(world, brain) == &tests::player(world));

    tests::player(world).life = advanced_platformer::LifeState::Dying;
    REQUIRE(advanced_platformer::livingTarget(world, brain) == nullptr);

    brain.target = advanced_platformer::ActorId{999};
    REQUIRE(advanced_platformer::livingTarget(world, brain) == nullptr);
}
