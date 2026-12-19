#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <string>
#include <vector>

#include "content/actor_definition.hpp"
#include "content/game_content.hpp"
#include "content/item_catalog.hpp"
#include "game.hpp"
#include "advanced_platformer/combat/combat.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "playtest.hpp"
#include "support/fixed_step.hpp"
#include "support/fixture_game.hpp"

TEST_CASE("A playtest bot follows the route to the exit")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    CHECK(results.front().outcome == advanced_platformer::PlaytestOutcome::Exit);
    CHECK(results.front().level == 1);
    CHECK(game.levelNumber() == 2);
}

TEST_CASE("A playtest samples the level's pacing every half second")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    const std::vector<advanced_platformer::PacingSample>& pacing = results.front().pacing;
    REQUIRE(pacing.size() > 2);
    CHECK(pacing.front().seconds == 0.0F);
    CHECK(pacing.front().health > 0);
    CHECK(pacing.back().seconds == Catch::Approx(results.front().seconds).margin(0.001));
    for (std::size_t sample = 1; sample < pacing.size(); ++sample)
    {
        INFO("sample " << sample);
        CHECK(pacing[sample].seconds > pacing[sample - 1].seconds);
        CHECK(pacing[sample].seconds - pacing[sample - 1].seconds <= Catch::Approx(0.5F));
        CHECK_FALSE(pacing[sample].piece.empty());
    }
}

TEST_CASE("A playtest counts damage against the bot's state when it was hurt")
{
    advanced_platformer::GameContent content =
        tests::fixtureContent("tests/fixtures/rooms/contact_enemy/pieces.json");
    content.npcScripts.loadScript("contact_enemy", "tests/fixtures/scripts/contact_enemy.lua");
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), "tests/fixtures/left_walking_bot"));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    const advanced_platformer::LevelPlaytest& level = results.front();
    CHECK(level.outcome == advanced_platformer::PlaytestOutcome::Defeated);
    REQUIRE(level.damageByNearestNpc.contains("test_contact_enemy"));
    const int damage = level.damageByNearestNpc.at("test_contact_enemy");
    CHECK(damage > 0);
    CHECK(level.damageByBotState == std::map<std::string, int>{{"walk", damage}});
}

TEST_CASE("A playtest records the level's tiles as it starts")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));
    const advanced_platformer::TileMap& map = game.currentLevel().map;
    const auto width = static_cast<std::size_t>(map.width());
    const auto height = static_cast<std::size_t>(map.height());

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    const std::vector<std::string>& rows = results.front().map;
    REQUIRE(rows.size() == height);
    for (const std::string& row : rows)
    {
        CHECK(row.size() == width);
        CHECK(row.find_first_not_of("#XG^.") == std::string::npos);
    }
    CHECK(rows.front().find('#') != std::string::npos);
    CHECK(std::ranges::any_of(rows, [](const std::string& row) { return row.contains('.'); }));
}

TEST_CASE("A playtest names each pickup the bot collects")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent("tests/fixtures/rooms/pickup_placement/pieces.json"),
            ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    REQUIRE(results.front().pickupsCollected > 0);
    int named = 0;
    for (const advanced_platformer::PacingSample& sample : results.front().pacing)
    {
        for (const std::string& item : sample.collected)
        {
            ++named;
            CHECK_FALSE(item.empty());
        }
    }
    CHECK(named == results.front().pickupsCollected);
}

TEST_CASE("A playtest names the bot's states in every pacing sample")
{
    advanced_platformer::GameContent content = tests::fixtureContent();
    content.gameCatalogs.actors.definitions.at("test_guard").team =
        advanced_platformer::Team::Enemy;
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    REQUIRE_FALSE(results.front().pacing.empty());
    std::set<std::string> named;
    for (const advanced_platformer::PacingSample& sample : results.front().pacing)
    {
        CHECK_FALSE(sample.botStates.empty());
        for (std::size_t index = 1; index < sample.botStates.size(); ++index)
        {
            CHECK(sample.botStates[index] != sample.botStates[index - 1]);
        }
        named.insert(sample.botStates.begin(), sample.botStates.end());
    }
    for (const auto& [state, damage] : results.front().damageByBotState)
    {
        CHECK(named.contains(state));
    }
    CHECK_FALSE(named.contains("none"));
}

TEST_CASE("A playtest records each NPC that starts targeting the bot")
{
    advanced_platformer::GameContent content = tests::fixtureContent();
    content.gameCatalogs.actors.definitions.at("test_guard").team =
        advanced_platformer::Team::Enemy;
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    int notices = 0;
    for (const advanced_platformer::PacingSample& sample : results.front().pacing)
    {
        for (const advanced_platformer::NpcNotice& notice : sample.noticed)
        {
            ++notices;
            CHECK_FALSE(notice.npc.empty());
            CHECK(notice.cells > 0.0F);
            CHECK(sample.npcsTargeting > 0);
        }
    }
    CHECK(notices > 0);
}

TEST_CASE("A playtest lists each NPC near the bot with its state and offset")
{
    advanced_platformer::GameContent content = tests::fixtureContent();
    content.gameCatalogs.actors.definitions.at("test_guard").team =
        advanced_platformer::Team::Enemy;
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    int listed = 0;
    for (const advanced_platformer::PacingSample& sample : results.front().pacing)
    {
        CHECK(static_cast<int>(sample.npcs.size()) == sample.npcsNear);
        for (const advanced_platformer::NpcNearby& npc : sample.npcs)
        {
            ++listed;
            CHECK(npc.npc == "test_guard");
            CHECK_FALSE(npc.state.empty());
        }
    }
    CHECK(listed > 0);
}

TEST_CASE("A playtest counts each NPC state visited near the bot, with its time and reach")
{
    advanced_platformer::GameContent content = tests::fixtureContent();
    content.gameCatalogs.actors.definitions.at("test_guard").team =
        advanced_platformer::Team::Enemy;
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    const advanced_platformer::LevelPlaytest& level = results.front();
    REQUIRE(level.npcStates.contains("test_guard"));
    for (const advanced_platformer::PacingSample& sample : level.pacing)
    {
        for (const advanced_platformer::NpcNearby& npc : sample.npcs)
        {
            CHECK(level.npcStates.at("test_guard").contains(npc.state));
        }
    }
    float seconds = 0.0F;
    for (const auto& [state, visits] : level.npcStates.at("test_guard"))
    {
        INFO(state);
        CHECK(visits.visits > 0);
        CHECK(visits.seconds >= 0.0F);
        CHECK(visits.reach >= 0.0F);
        seconds += visits.seconds;
    }
    CHECK(seconds > 0.0F);
    CHECK(seconds <= Catch::Approx(level.seconds));
}

TEST_CASE("A playtest records a hazard that hurts the bot as an interaction")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent("tests/fixtures/rooms/spikes/pieces.json"),
            "tests/fixtures/left_walking_bot"));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 5.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    const advanced_platformer::LevelPlaytest& level = results.front();
    REQUIRE(level.interactions.contains("hazardHit"));
    int listed = 0;
    for (const advanced_platformer::PacingSample& sample : level.pacing)
    {
        for (const advanced_platformer::Interaction& interaction : sample.interactions)
        {
            ++listed;
            CHECK(interaction.kind == "hazardHit");
            CHECK(interaction.actor == "player");
            CHECK(interaction.by == "hazard");
        }
    }
    CHECK(listed == level.interactions.at("hazardHit"));
}

TEST_CASE("A playtest counts each weapon's shots and the hits it lands")
{
    advanced_platformer::GameContent content = tests::fixtureContent();
    content.gameCatalogs.items = advanced_platformer::parseItemCatalog(
        R"({"items": {
            "gun": {"name": "Pistol", "icon": {"position": [0, 0], "size": [8, 8]},
                    "maximumStack": 1, "weapon": {"ammo": "rounds", "ranged": {}}},
            "rounds": {"name": "Ammo", "icon": {"position": [8, 0], "size": [8, 8]},
                       "maximumStack": 24}}})",
        "weapon fixture");
    advanced_platformer::ActorDefinition& player =
        content.gameCatalogs.actors.definitions.at(content.gameCatalogs.actors.player);
    player.startingItems = {{.item = "gun", .quantity = 1}, {.item = "rounds", .quantity = 24}};
    advanced_platformer::ActorDefinition& guard =
        content.gameCatalogs.actors.definitions.at("test_guard");
    guard.team = advanced_platformer::Team::Enemy;
    guard.health = 1;
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    REQUIRE(results.front().weapons.contains("Pistol"));
    const advanced_platformer::WeaponUse& pistol = results.front().weapons.at("Pistol");
    CHECK(pistol.shots > 0);
    CHECK(pistol.hits > 0);
    CHECK(pistol.hits <= pistol.shots);
    CHECK(pistol.damage == pistol.hits);
    CHECK(pistol.kills > 0);
}

TEST_CASE("A playtest moves on to the next level after a timeout")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 2, tests::FixedStepSeconds, tests::FixedStepSeconds);

    REQUIRE(results.size() == 2);
    CHECK(results[0].outcome == advanced_platformer::PlaytestOutcome::Timeout);
    CHECK(results[0].level == 1);
    CHECK(results[1].level == 2);
    CHECK(results[1].runSeed == results[0].runSeed);
}

TEST_CASE("A playtest calls a level stuck after 15 seconds in no new cell")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), "tests/fixtures/standing_bot"));

    const std::vector<advanced_platformer::LevelPlaytest> results =
        advanced_platformer::playtestRun(game, 1, 60.0F, tests::FixedStepSeconds);

    REQUIRE(results.size() == 1);
    CHECK(results.front().outcome == advanced_platformer::PlaytestOutcome::Stuck);
    CHECK(results.front().seconds == Catch::Approx(15.0F).margin(0.1));
}

TEST_CASE("Playing until a level leaves the game where the run reached that level")
{
    advanced_platformer::Game replay = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));
    advanced_platformer::Game run = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    advanced_platformer::playtestUntilLevel(replay, 3, 60.0F, tests::FixedStepSeconds);
    const std::vector<advanced_platformer::LevelPlaytest> played =
        advanced_platformer::playtestRun(run, 2, 60.0F, tests::FixedStepSeconds);

    REQUIRE(played.size() == 2);
    CHECK(replay.levelNumber() == 3);
    CHECK(replay.levelSeed() == run.levelSeed());
    CHECK(replay.runSeed() == run.runSeed());
    CHECK(replay.playerHealth().current == run.playerHealth().current);
}

TEST_CASE("Playing until the first level plays nothing")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));
    const std::uint32_t levelSeed = game.levelSeed();

    advanced_platformer::playtestUntilLevel(game, 1, 60.0F, tests::FixedStepSeconds);

    CHECK(game.levelNumber() == 1);
    CHECK(game.levelSeed() == levelSeed);
}

TEST_CASE("Playing until a level the bot is defeated before is refused")
{
    advanced_platformer::GameContent content =
        tests::fixtureContent("tests/fixtures/rooms/contact_enemy/pieces.json");
    content.npcScripts.loadScript("contact_enemy", "tests/fixtures/scripts/contact_enemy.lua");
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            std::move(content), "tests/fixtures/left_walking_bot"));

    REQUIRE_THROWS_WITH(
        advanced_platformer::playtestUntilLevel(game, 2, 60.0F, tests::FixedStepSeconds),
        "The bot was defeated on level 1 of run seed 1, before level 2");
}

TEST_CASE("Playing until a level below 1 is refused")
{
    advanced_platformer::Game game = tests::fixtureGame(
        advanced_platformer::playtestContent(
            tests::fixtureContent(), ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS));

    REQUIRE_THROWS_WITH(
        advanced_platformer::playtestUntilLevel(game, 0, 60.0F, tests::FixedStepSeconds),
        "The level to play until must be 1 or more");
}

TEST_CASE("A level playtest is written as one JSON line")
{
    const advanced_platformer::LevelPlaytest level{
        .runSeed = 7,
        .level = 2,
        .levelSeed = 11,
        .outcome = advanced_platformer::PlaytestOutcome::Stuck,
        .damageByNearestNpc = {{"rat", 2}},
        .damageByBotState = {{"kite", 2}},
        .endCell = {3, 4},
        .map = {"#.", "XG"},
        .pacing =
            {{.seconds = 0.5F,
              .health = 3,
              .damage = 1,
              .npcsNear = 2,
              .npcsTargeting = 1,
              .npcs = {{.npc = "rat", .state = "chase", .right = -1.5F, .above = 2.0F}},
              .noticed = {{.npc = "rat", .cells = 2.5F}},
              .collected = {"Health potion"},
              .interactions = {{.kind = "hitIntoHazard", .actor = "player", .by = "hazard"}},
              .botStates = {"explore", "dodge"},
              .piece = "den",
              .cell = {5, 6}}},
        .npcStates = {{"rat", {{"chase", {.visits = 2, .seconds = 1.5F, .reach = 3.0F}}}}},
        .interactions = {{"hitIntoHazard", 1}}};

    const std::string text = advanced_platformer::formatLevelPlaytest(level);

    CHECK(text.find('\n') == std::string::npos);
    CHECK(text.find(R"("outcome":"stuck")") != std::string::npos);
    CHECK(text.find(R"("damageByNearestNpc":{"rat":2})") != std::string::npos);
    CHECK(text.find(R"("damageByBotState":{"kite":2})") != std::string::npos);
    CHECK(text.find(R"("endCell":[3,4])") != std::string::npos);
    CHECK(text.find(R"("map":["#.","XG"])") != std::string::npos);
    CHECK(
        text.find(
            R"("pacing":[{"seconds":0.5,"health":3,"damage":1,"npcsNear":2,"npcsTargeting":1,)"
            R"("npcs":[{"npc":"rat","state":"chase","right":-1.5,"above":2}],)"
            R"("noticed":[{"npc":"rat","cells":2.5}],"collected":["Health potion"],)"
            R"("interactions":[{"kind":"hitIntoHazard","actor":"player","by":"hazard"}],)"
            R"("botStates":["explore","dodge"],"piece":"den",)"
            R"("cell":[5,6]}])") != std::string::npos);
    CHECK(
        text.find(R"("npcStates":{"rat":{"chase":{"visits":2,"seconds":1.5,"reach":3}}})") !=
        std::string::npos);
    CHECK(text.find(R"("interactions":{"hitIntoHazard":1})") != std::string::npos);
}
