#include <catch2/catch_message.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/catch_test_macros.hpp>

#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/coordinates.hpp"
#include "advanced_platformer/movement/platformer_movement.hpp"
#include "advanced_platformer/navigation/path_follower.hpp"
#include "advanced_platformer/navigation/platformer_cells.hpp"
#include "advanced_platformer/npc/npc.hpp"
#include "advanced_platformer/npc/npc_state_machine.hpp"
#include "advanced_platformer/world/pickup.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "advanced_platformer/world/world.hpp"
#include "advanced_platformer/world/world_simulation.hpp"
#include "support/actor_builder.hpp"
#include "support/actor_components.hpp"
#include "support/pursuer_npc.hpp"
#include "lua_npc_scripts.hpp"
#include "support/tile_map_builder.hpp"
#include "support/tile_size.hpp"
#include "support/add_player.hpp"
#include "support/fixed_step.hpp"

TEST_CASE("World simulation senses decides and moves an NPC in one update", "[world][simulation]")
{
    advanced_platformer::TileMap map = tests::TileMapBuilder({"........", "........", "########"});
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);

    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 12.0F})
                                            .atFeet({70.0F, 28.0F})
                                            .platforming()
                                            .withHealth(3, 3)
                                            .onTeam(advanced_platformer::Team::Player);
    const advanced_platformer::ActorId playerId = tests::addPlayer(world, player);

    advanced_platformer::Actor npc = tests::ActorBuilder::sized({12.0F, 12.0F})
                                         .atFeet({22.0F, 28.0F})
                                         .flying(60.0F)
                                         .withHealth(3, 3)
                                         .onTeam(advanced_platformer::Team::Enemy)
                                         .withPrimary(advanced_platformer::BiteAttack{})
                                         .thinking({96.0F, 1.0F})
                                         .running(tests::pursuerMachine());
    const advanced_platformer::ActorId npcId = world.addActor(npc);

    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);

    advanced_platformer::Actor& storedNpc = tests::actor(world, npcId);
    const advanced_platformer::NpcBrain& brain =
        tests::component<advanced_platformer::NpcBrain>(storedNpc);
    REQUIRE(brain.target == playerId);
    REQUIRE(
        advanced_platformer::activeNpcMachineState(
            tests::component<advanced_platformer::NpcMachine>(storedNpc))
            .name == "chase");
    REQUIRE(storedNpc.body.bounds.topLeft.x > 16.0F);
}

TEST_CASE("World simulation lets a ranged NPC shoot a visible player", "[world][simulation]")
{
    advanced_platformer::TileMap map = tests::TileMapBuilder({".....", ".....", "#####"});
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);

    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 12.0F})
                                            .atFeet({54.0F, 28.0F})
                                            .platforming()
                                            .withHealth(3, 3)
                                            .onTeam(advanced_platformer::Team::Player);
    tests::addPlayer(world, player);

    advanced_platformer::Actor npc = tests::ActorBuilder::sized({12.0F, 12.0F})
                                         .atFeet({22.0F, 28.0F})
                                         .flying(60.0F)
                                         .withHealth(3, 3)
                                         .onTeam(advanced_platformer::Team::Enemy)
                                         .withPrimary(advanced_platformer::RangedWeapon{})
                                         .thinking({96.0F, 1.0F})
                                         .running(tests::pursuerMachine());
    const advanced_platformer::ActorId npcId = world.addActor(npc);

    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);

    REQUIRE(world.projectiles().size() == 1);
    REQUIRE(world.projectiles().front().owner == npcId);
    REQUIRE(world.projectiles().front().velocity.x > 0.0F);
    advanced_platformer::Actor& storedNpc = tests::actor(world, npcId);
    REQUIRE(storedNpc.body.bounds.topLeft.x == 16.0F);
}

TEST_CASE("World simulation lets an NPC hear a shot on the next update", "[world][simulation]")
{
    advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "........", "...x....", "########"})
            .where('x', tests::Tile().blocksSight());
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);

    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 12.0F})
                                            .atFeet({86.0F, 48.0F})
                                            .platforming()
                                            .withHealth(3, 3)
                                            .onTeam(advanced_platformer::Team::Player)
                                            .withPrimary(advanced_platformer::RangedWeapon{});
    player.intentions.aimDirection = {1.0F, 0.0F};
    player.intentions.primaryAttackPressed = true;
    const advanced_platformer::ActorId playerId = tests::addPlayer(world, player);

    advanced_platformer::Actor npc = tests::ActorBuilder::sized({12.0F, 12.0F})
                                         .atFeet({22.0F, 48.0F})
                                         .flying(60.0F)
                                         .withHealth(3, 3)
                                         .onTeam(advanced_platformer::Team::Enemy)
                                         .thinking({96.0F, 1.0F})
                                         .running(tests::pursuerMachine());
    const advanced_platformer::ActorId npcId = world.addActor(npc);

    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
    REQUIRE(world.projectiles().size() == 1);
    advanced_platformer::Actor& storedNpc = tests::actor(world, npcId);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(storedNpc).target.has_value());

    advanced_platformer::Actor& storedPlayer = tests::actor(world, playerId);
    storedPlayer.intentions.primaryAttackPressed = false;
    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);

    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(world, npcId).targetVisible);
    REQUIRE(
        advanced_platformer::activeNpcMachineState(
            tests::component<advanced_platformer::NpcMachine>(world, npcId))
            .name == "chase");
}

TEST_CASE(
    "World simulation turns a shot NPC on a shooter beyond its notice distance",
    "[world][simulation]")
{
    advanced_platformer::TileMap map =
        tests::TileMapBuilder({"............", "............", "############"});
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);

    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 12.0F})
                                            .atFeet({150.0F, 32.0F})
                                            .platforming()
                                            .withHealth(3, 3)
                                            .onTeam(advanced_platformer::Team::Player)
                                            .withPrimary(advanced_platformer::RangedWeapon{});
    player.intentions.aimDirection = {-1.0F, 0.0F};
    player.intentions.primaryAttackPressed = true;
    const advanced_platformer::ActorId playerId = tests::addPlayer(world, player);

    advanced_platformer::Actor npc = tests::ActorBuilder::sized({12.0F, 12.0F})
                                         .atFeet({22.0F, 32.0F})
                                         .flying(60.0F)
                                         .withHealth(3, 3)
                                         .onTeam(advanced_platformer::Team::Enemy)
                                         .thinking({16.0F, 1.0F})
                                         .running(tests::pursuerMachine());
    const advanced_platformer::ActorId npcId = world.addActor(npc);

    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
    tests::actor(world, playerId).intentions.primaryAttackPressed = false;
    for (int step = 0;
         step < 120 && tests::component<advanced_platformer::Health>(world, npcId).current == 3;
         ++step)
    {
        REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target);
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
    }
    REQUIRE(tests::component<advanced_platformer::Health>(world, npcId).current == 2);

    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);

    REQUIRE(tests::component<advanced_platformer::NpcPerception>(world, npcId).recentlyHit);
    REQUIRE(tests::component<advanced_platformer::NpcBrain>(world, npcId).target == playerId);
    REQUIRE(
        advanced_platformer::activeNpcMachineState(
            tests::component<advanced_platformer::NpcMachine>(world, npcId))
            .name == "chase");
}

TEST_CASE("World simulation continuously patrols a ground NPC", "[world][simulation]")
{
    advanced_platformer::TileMap map = tests::TileMapBuilder(
        {"..........", "..........", "..........", "....###...", "..........", "##########"});
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);
    constexpr advanced_platformer::Cell LowerEndpoint{2, 4};
    constexpr advanced_platformer::Cell UpperEndpoint{4, 2};
    const glm::vec2 lowerFeet = advanced_platformer::feetInCell(tests::TileSize, LowerEndpoint);
    const glm::vec2 upperFeet = advanced_platformer::feetInCell(tests::TileSize, UpperEndpoint);

    advanced_platformer::Actor npc = tests::ActorBuilder::sized({12.0F, 12.0F})
                                         .atFeet(lowerFeet)
                                         .platforming()
                                         .patrolling(lowerFeet, upperFeet)
                                         .thinking({})
                                         .running(tests::pursuerMachine());
    tests::component<advanced_platformer::PlatformerMovement>(npc).grounded = true;
    const advanced_platformer::ActorId npcId = world.addActor(npc);

    bool enteredPatrol = false;
    bool wasAirborne = false;
    bool reachedUpperEndpoint = false;
    bool switchedTowardLowerEndpoint = false;
    bool returnedToLowerEndpoint = false;
    int completedPatrolLegs = 0;
    bool previousHeadingToSecond = true;
    for (int tick = 0; tick < 1200 && completedPatrolLegs < 4; ++tick)
    {
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
        advanced_platformer::Actor& storedNpc = tests::actor(world, npcId);
        const advanced_platformer::PlatformerMovement& movement =
            tests::component<advanced_platformer::PlatformerMovement>(storedNpc);
        const advanced_platformer::Patrol& patrol =
            tests::component<advanced_platformer::Patrol>(storedNpc);
        const advanced_platformer::Cell cell = advanced_platformer::cellAtFeet(
            tests::TileSize, advanced_platformer::feetOf(storedNpc.body.bounds));

        enteredPatrol =
            enteredPatrol || advanced_platformer::activeNpcMachineState(
                                 tests::component<advanced_platformer::NpcMachine>(storedNpc))
                                     .name == "patrol";
        wasAirborne = wasAirborne || !movement.grounded;
        reachedUpperEndpoint = reachedUpperEndpoint || (movement.grounded && cell == UpperEndpoint);
        switchedTowardLowerEndpoint =
            switchedTowardLowerEndpoint || (reachedUpperEndpoint && !patrol.headingToSecond);
        returnedToLowerEndpoint =
            returnedToLowerEndpoint ||
            (switchedTowardLowerEndpoint && movement.grounded && cell == LowerEndpoint);
        if (patrol.headingToSecond != previousHeadingToSecond)
        {
            ++completedPatrolLegs;
            previousHeadingToSecond = patrol.headingToSecond;
        }
    }

    REQUIRE(enteredPatrol);
    REQUIRE(wasAirborne);
    REQUIRE(reachedUpperEndpoint);
    REQUIRE(switchedTowardLowerEndpoint);
    REQUIRE(returnedToLowerEndpoint);
    REQUIRE(completedPatrolLegs == 4);
}

TEST_CASE(
    "A slow ground NPC stays grounded on a long lower-platform patrol",
    "[world][simulation][platformer][regression]")
{
    // The raised platform provides an unnecessary jump route above the continuous floor.
    advanced_platformer::TileMap map =
        tests::TileMapBuilder({".....###.....", ".............", ".............", "#############"});
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);
    constexpr advanced_platformer::Cell FirstEndpoint{4, 2};
    constexpr advanced_platformer::Cell SpawnCell{12, 2};
    constexpr advanced_platformer::Cell SecondEndpoint{12, 2};
    const glm::vec2 firstFeet = advanced_platformer::feetInCell(tests::TileSize, FirstEndpoint);
    const glm::vec2 secondFeet = advanced_platformer::feetInCell(tests::TileSize, SecondEndpoint);

    advanced_platformer::Actor npc = tests::ActorBuilder::sized({12.0F, 20.0F})
                                         .inCell(SpawnCell)
                                         .platforming()
                                         .patrolling(firstFeet, secondFeet)
                                         .thinking({})
                                         .running(tests::pursuerMachine());
    tests::component<advanced_platformer::PlatformerMovement>(npc).config.maximumSpeed = 60.0F;
    tests::component<advanced_platformer::PlatformerMovement>(npc).grounded = true;
    tests::component<advanced_platformer::Patrol>(npc).headingToSecond = false;
    const advanced_platformer::ActorId npcId = world.addActor(npc);

    bool becameAirborne = false;
    bool completedPatrolLeg = false;
    for (int tick = 0; tick < 900 && !completedPatrolLeg; ++tick)
    {
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
        advanced_platformer::Actor& storedNpc = tests::actor(world, npcId);
        becameAirborne =
            becameAirborne ||
            !tests::component<advanced_platformer::PlatformerMovement>(storedNpc).grounded;
        completedPatrolLeg =
            tests::component<advanced_platformer::Patrol>(storedNpc).headingToSecond;
    }

    REQUIRE(completedPatrolLeg);
    REQUIRE_FALSE(becameAirborne);
}

TEST_CASE(
    "A ground NPC resumes patrol after forgetting its target at a platform edge",
    "[world][simulation][platformer][regression]")
{
    advanced_platformer::TileMap map =
        tests::TileMapBuilder({"........", "........", "..###...", "........", "########"});
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);

    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 12.0F})
                                            .atFeet({104.0F, 64.0F})
                                            .platforming()
                                            .withHealth(3, 3)
                                            .onTeam(advanced_platformer::Team::Player);
    const advanced_platformer::ActorId playerId = tests::addPlayer(world, player);

    constexpr advanced_platformer::Cell LeftPatrolCell{2, 1};
    constexpr advanced_platformer::Cell RightPatrolCell{4, 1};
    const glm::vec2 leftPatrolFeet =
        advanced_platformer::feetInCell(tests::TileSize, LeftPatrolCell);
    const glm::vec2 rightPatrolFeet =
        advanced_platformer::feetInCell(tests::TileSize, RightPatrolCell);

    constexpr float PlatformRightEdge = 80.0F;
    // Its feet have crossed into the unsupported cell, but the left side of its
    // collider still overlaps the platform and remains grounded.
    advanced_platformer::Actor zombie = tests::ActorBuilder::sized({12.0F, 20.0F})
                                            .atFeet({PlatformRightEdge + 0.5F, 32.0F})
                                            .platforming()
                                            .withHealth(3, 3)
                                            .onTeam(advanced_platformer::Team::Enemy)
                                            .patrolling(leftPatrolFeet, rightPatrolFeet)
                                            .thinking({16.0F, 0.01F})
                                            .running(tests::pursuerMachine());
    // Preserve the movement that carried it toward the last-known player position.
    zombie.body.velocity.x = 100.0F;
    tests::component<advanced_platformer::PlatformerMovement>(zombie).grounded = true;
    tests::component<advanced_platformer::NpcMachine>(zombie).active =
        advanced_platformer::npcMachineStateNamed(
            tests::component<advanced_platformer::NpcMachine>(zombie).definition, "chase");
    tests::component<advanced_platformer::NpcBrain>(zombie).target = playerId;
    tests::component<advanced_platformer::NpcBrain>(zombie).lastKnownTargetFeet = {88.0F, 32.0F};
    tests::component<advanced_platformer::NpcBrain>(zombie).targetMemoryRemaining = 0.01F;
    tests::component<advanced_platformer::Patrol>(zombie).headingToSecond = false;
    const advanced_platformer::ActorId zombieId = world.addActor(zombie);

    // Phase 1: Expiring the memory at the edge switches the zombie back to patrol.
    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);

    advanced_platformer::Actor& storedZombie = tests::actor(world, zombieId);
    REQUIRE(
        advanced_platformer::activeNpcMachineState(
            tests::component<advanced_platformer::NpcMachine>(storedZombie))
            .name == "patrol");
    REQUIRE_FALSE(tests::component<advanced_platformer::NpcBrain>(storedZombie).target.has_value());

    // Phase 2: The resumed patrol carries it back toward the left endpoint.
    for (int tick = 0; tick < 180; ++tick)
    {
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
    }

    const glm::vec2 finalFeet =
        advanced_platformer::feetOf(tests::actor(world, zombieId).body.bounds);
    CAPTURE(finalFeet.x, finalFeet.y);
    REQUIRE(finalFeet.x < rightPatrolFeet.x);
}

TEST_CASE(
    "A ground NPC pursues a remembered airborne position after losing sight of the player",
    "[world][simulation][platformer][regression]")
{
    // The player jumps from the floor beside the raised platform. Its solid
    // edge hides the player before the jump and again after landing.
    advanced_platformer::TileMap map = tests::TileMapBuilder(
        {"..........", "..........", "...#######", "..........", "##########"});
    constexpr int JumpAndLandingTicks = 40;
    constexpr int RememberedChaseTicks = 30;

    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);
    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 20.0F})
                                            .inCell({2, 3})
                                            .platforming()
                                            .onTeam(advanced_platformer::Team::Player);
    tests::component<advanced_platformer::PlatformerMovement>(player).grounded = true;
    const advanced_platformer::ActorId playerId = tests::addPlayer(world, player);

    advanced_platformer::Actor zombie = tests::ActorBuilder::sized({12.0F, 20.0F})
                                            .inCell({7, 1})
                                            .platforming()
                                            .onTeam(advanced_platformer::Team::Enemy)
                                            .thinking({})
                                            .running(tests::pursuerMachine());
    tests::component<advanced_platformer::PlatformerMovement>(zombie).grounded = true;
    const advanced_platformer::ActorId zombieId = world.addActor(zombie);

    const auto jumpAndLand = [&]()
    {
        bool seenDuringJump = false;
        for (int tick = 0; tick < JumpAndLandingTicks; ++tick)
        {
            advanced_platformer::Actor& storedPlayer = tests::actor(world, playerId);
            storedPlayer.intentions.jumpPressed = tick == 0;
            storedPlayer.intentions.jumpHeld = tick < 25;
            advanced_platformer::updateWorldSimulation(
                map, world, tests::FixedStepSeconds, scripts);
            advanced_platformer::Actor& storedZombie = tests::actor(world, zombieId);
            seenDuringJump =
                seenDuringJump ||
                (tests::component<advanced_platformer::NpcPerception>(storedZombie).targetVisible &&
                 advanced_platformer::activeNpcMachineState(
                     tests::component<advanced_platformer::NpcMachine>(storedZombie))
                         .name == "chase");
        }
        return seenDuringJump;
    };
    const auto requireUnseenChase = [&]() -> advanced_platformer::Actor&
    {
        advanced_platformer::Actor& zombie = tests::actor(world, zombieId);
        REQUIRE_FALSE(tests::component<advanced_platformer::NpcPerception>(zombie).targetVisible);
        REQUIRE(tests::component<advanced_platformer::NpcBrain>(zombie).target == playerId);
        REQUIRE(
            tests::component<advanced_platformer::NpcBrain>(zombie).targetMemoryRemaining > 0.0F);
        REQUIRE(
            advanced_platformer::activeNpcMachineState(
                tests::component<advanced_platformer::NpcMachine>(zombie))
                .name == "chase");
        return zombie;
    };

    // First the player jumps into view and lands behind the platform's solid edge.
    REQUIRE(jumpAndLand());
    advanced_platformer::Actor& rememberedZombie = requireUnseenChase();
    const glm::vec2 lastKnownFeet =
        tests::component<advanced_platformer::NpcBrain>(rememberedZombie).lastKnownTargetFeet;
    REQUIRE_FALSE(
        advanced_platformer::canStandAt(
            map,
            advanced_platformer::cellAtFeet(tests::TileSize, lastKnownFeet),
            rememberedZombie.body.bounds.size));
    const float startingDistance =
        glm::distance(advanced_platformer::feetOf(rememberedZombie.body.bounds), lastKnownFeet);

    // Then the zombie pursues the airborne remembered point until it sees the player
    // again. Check progress without prescribing a goal cell.
    float distanceToRememberedPosition = startingDistance;
    for (int tick = 0; tick < RememberedChaseTicks; ++tick)
    {
        CAPTURE(tick);
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
        if (tests::component<advanced_platformer::NpcPerception>(tests::actor(world, zombieId))
                .targetVisible)
        {
            break;
        }
        advanced_platformer::Actor& storedZombie = requireUnseenChase();
        REQUIRE(
            tests::component<advanced_platformer::NpcBrain>(storedZombie).lastKnownTargetFeet ==
            lastKnownFeet);
        distanceToRememberedPosition =
            glm::distance(advanced_platformer::feetOf(storedZombie.body.bounds), lastKnownFeet);
    }
    CAPTURE(startingDistance, distanceToRememberedPosition);
    constexpr float MinimumPursuitProgress = 0.5F * tests::TileSize;
    REQUIRE(distanceToRememberedPosition < startingDistance - MinimumPursuitProgress);
}

TEST_CASE(
    "A ground NPC approaches a visible player supported at a platform edge",
    "[world][simulation][platformer][regression]")
{
    advanced_platformer::TileMap map = tests::TileMapBuilder(
        {"..........", "..........", "..#######.", "..........", "##########"});
    constexpr int MaximumChaseTicks = 180;
    const glm::vec2 upperPlatformFeet = advanced_platformer::feetInCell(tests::TileSize, {2, 1});
    const float platformLeftEdge = advanced_platformer::cellCorner(tests::TileSize, {2, 2}).x;
    // Control: feet at the first cell's centre. Regression: feet just outside
    // the platform, while part of the player's collider is still supported.
    const bool feetOutsidePlatform = GENERATE(false, true);
    const glm::vec2 playerFeet{
        feetOutsidePlatform ? platformLeftEdge - 0.5F : upperPlatformFeet.x, upperPlatformFeet.y};
    CAPTURE(feetOutsidePlatform);

    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);
    advanced_platformer::Actor player = tests::ActorBuilder::sized({12.0F, 20.0F})
                                            .atFeet(playerFeet)
                                            .platforming()
                                            .onTeam(advanced_platformer::Team::Player);
    tests::component<advanced_platformer::PlatformerMovement>(player).grounded = true;
    const advanced_platformer::ActorId playerId = tests::addPlayer(world, player);

    advanced_platformer::Actor zombie = tests::ActorBuilder::sized({12.0F, 20.0F})
                                            .inCell({6, 1})
                                            .platforming()
                                            .onTeam(advanced_platformer::Team::Enemy)
                                            .withPrimary(advanced_platformer::BiteAttack{})
                                            .thinking({})
                                            .running(tests::pursuerMachine());
    tests::component<advanced_platformer::PlatformerMovement>(zombie).grounded = true;
    const advanced_platformer::ActorId zombieId = world.addActor(zombie);

    const auto requireVisiblePlayerDistance = [&]()
    {
        advanced_platformer::Actor& storedZombie = tests::actor(world, zombieId);
        advanced_platformer::Actor& storedPlayer = tests::actor(world, playerId);
        REQUIRE(tests::component<advanced_platformer::NpcPerception>(storedZombie).targetVisible);
        REQUIRE(tests::component<advanced_platformer::PlatformerMovement>(storedPlayer).grounded);
        REQUIRE(advanced_platformer::feetOf(storedPlayer.body.bounds) == playerFeet);
        return glm::distance(advanced_platformer::feetOf(storedZombie.body.bounds), playerFeet);
    };

    // Establish the visible chase before measuring progress toward the edge.
    advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
    REQUIRE(
        advanced_platformer::activeNpcMachineState(
            tests::component<advanced_platformer::NpcMachine>(world, zombieId))
            .name == "chase");
    const float startingDistance = requireVisiblePlayerDistance();
    constexpr float CloseDistance = 2.0F * tests::TileSize;
    REQUIRE(startingDistance > CloseDistance);

    // Keep the player visible, grounded, and still supported as the zombie approaches.
    float distanceToPlayer = startingDistance;
    for (int tick = 0; tick < MaximumChaseTicks && distanceToPlayer > CloseDistance; ++tick)
    {
        CAPTURE(tick);
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
        distanceToPlayer = requireVisiblePlayerDistance();
    }
    CAPTURE(startingDistance, distanceToPlayer);
    REQUIRE(distanceToPlayer <= CloseDistance);
}

TEST_CASE(
    "A bat continuously patrols around a platform corner",
    "[world][simulation][flying][regression]")
{
    advanced_platformer::TileMap map = tests::TileMapBuilder(
        {"..........", "..........", "..........", "....###...", "..........", "##########"});
    // The bat must rise beside the platform before turning over its top edge.
    // Both endpoints are reachable with ample clearance for its 12 x 8 body.
    const glm::vec2 lowerFeet = GENERATE(glm::vec2{56.0F, 80.0F}, glm::vec2{120.0F, 80.0F});
    const glm::vec2 upperFeet{88.0F, 48.0F};

    advanced_platformer::Actor bat = tests::ActorBuilder::sized({12.0F, 8.0F})
                                         .atFeet(lowerFeet)
                                         .flying(60.0F)
                                         .patrolling(lowerFeet, upperFeet)
                                         .thinking({})
                                         .running(tests::pursuerMachine());
    advanced_platformer::World world;
    advanced_platformer::LuaNpcScripts scripts;
    tests::loadPursuerScript(scripts);
    const advanced_platformer::ActorId batId = world.addActor(bat);

    int completedPatrolLegs = 0;
    bool headingToSecond = true;
    for (int tick = 0; tick < 1200 && completedPatrolLegs < 4; ++tick)
    {
        advanced_platformer::updateWorldSimulation(map, world, tests::FixedStepSeconds, scripts);
        advanced_platformer::Actor& storedBat = tests::actor(world, batId);
        if (tests::component<advanced_platformer::Patrol>(storedBat).headingToSecond !=
            headingToSecond)
        {
            const glm::vec2 expectedFeet = headingToSecond ? upperFeet : lowerFeet;
            const glm::vec2 actualFeet = advanced_platformer::feetOf(storedBat.body.bounds);
            CAPTURE(tick, completedPatrolLegs, actualFeet.x, actualFeet.y);
            REQUIRE(glm::distance(actualFeet, expectedFeet) <= 2.0F);
            ++completedPatrolLegs;
            headingToSecond =
                tests::component<advanced_platformer::Patrol>(storedBat).headingToSecond;
        }
    }

    advanced_platformer::Actor& storedBat = tests::actor(world, batId);
    const glm::vec2 finalFeet = advanced_platformer::feetOf(storedBat.body.bounds);
    CAPTURE(
        finalFeet.x,
        finalFeet.y,
        tests::component<advanced_platformer::PathFollower>(storedBat).nextStep,
        completedPatrolLegs);
    REQUIRE(completedPatrolLegs == 4);
}
