#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <utility>

#include "game.hpp"
#include "lua_npc_scripts.hpp"
#include "session/watched_run.hpp"
#include "advanced_platformer/input/input_state.hpp"
#include "support/fixed_step.hpp"
#include "support/fixture_game.hpp"

namespace
{
    constexpr int MaximumSimulationTicks = 12000;

    advanced_platformer::InputIntentions walkingLeft()
    {
        advanced_platformer::InputIntentions intentions;
        intentions.direction.x = -1.0F;
        return intentions;
    }
}

TEST_CASE("A watched run ends when the player is defeated", "[app][watched-run]")
{
    advanced_platformer::GameContent content =
        tests::fixtureContent("tests/fixtures/rooms/contact_enemy/pieces.json");
    content.npcScripts.loadScript("contact_enemy", "tests/fixtures/scripts/contact_enemy.lua");
    advanced_platformer::Game game = tests::fixtureGame(std::move(content));
    const advanced_platformer::WatchedRun run = advanced_platformer::watchRun(game, std::nullopt);

    for (int tick = 0; tick < MaximumSimulationTicks && game.runSeed() == 1U; ++tick)
    {
        REQUIRE_FALSE(advanced_platformer::watchedRunEnded(run, game));
        game.update(walkingLeft(), tests::FixedStepSeconds);
    }

    REQUIRE(game.runSeed() != 1U);
    CHECK(advanced_platformer::watchedRunEnded(run, game));
}

TEST_CASE("A watched run ends when the player leaves its last level", "[app][watched-run]")
{
    advanced_platformer::Game game = tests::fixtureGame("tests/fixtures/rooms/finish/pieces.json");
    const advanced_platformer::WatchedRun lastLevelTwo = advanced_platformer::watchRun(game, 2);
    const advanced_platformer::WatchedRun endless =
        advanced_platformer::watchRun(game, std::nullopt);

    for (int tick = 0; tick < MaximumSimulationTicks && game.levelNumber() < 3; ++tick)
    {
        CHECK(advanced_platformer::watchedRunEnded(lastLevelTwo, game) == (game.levelNumber() > 2));
        game.update(walkingLeft(), tests::FixedStepSeconds);
    }

    REQUIRE(game.levelNumber() == 3);
    CHECK(advanced_platformer::watchedRunEnded(lastLevelTwo, game));
    CHECK_FALSE(advanced_platformer::watchedRunEnded(endless, game));
}
