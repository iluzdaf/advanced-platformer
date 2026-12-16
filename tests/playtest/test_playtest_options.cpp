#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

#include "playtest.hpp"
#include "playtest_options.hpp"

namespace
{
    advanced_platformer::PlaytestOptions parsed(std::initializer_list<const char*> options)
    {
        std::vector<std::string> text{"advanced_platformer_playtest"};
        text.insert(text.end(), options.begin(), options.end());
        std::vector<char*> arguments;
        arguments.reserve(text.size());
        for (std::string& argument : text)
        {
            arguments.push_back(argument.data());
        }
        return advanced_platformer::parsePlaytestOptions(arguments);
    }
}

TEST_CASE(
    "A playtest needs a run seed and a level count and plays from level 1 to the screen",
    "[playtest][options]")
{
    const advanced_platformer::PlaytestOptions options = parsed({"--seed", "24", "--levels", "5"});

    CHECK(options.runSeed == 24U);
    CHECK(options.levels == 5);
    CHECK(options.firstLevel == 1);
    CHECK(options.secondsPerLevel == advanced_platformer::DefaultPlaytestSecondsPerLevel);
    CHECK_FALSE(options.assetDirectory.has_value());
    CHECK_FALSE(options.botDirectory.has_value());
    CHECK_FALSE(options.recordFile.has_value());
}

TEST_CASE("A playtest takes the game's option names in any order", "[playtest][options]")
{
    const advanced_platformer::PlaytestOptions options = parsed(
        {"--record",
         "run.jsonl",
         "--bot",
         "bot",
         "--assets",
         "content",
         "--seconds",
         "300",
         "--level",
         "4",
         "--levels",
         "2",
         "--seed",
         "7"});

    CHECK(options.runSeed == 7U);
    CHECK(options.levels == 2);
    CHECK(options.firstLevel == 4);
    CHECK(options.secondsPerLevel == 300.0F);
    CHECK(options.assetDirectory == std::filesystem::path("content"));
    CHECK(options.botDirectory == std::filesystem::path("bot"));
    CHECK(options.recordFile == std::filesystem::path("run.jsonl"));
}

TEST_CASE("A playtest without a run seed or level count is refused", "[playtest][options]")
{
    CHECK_THROWS_WITH(parsed({"--levels", "5"}), Catch::Matchers::ContainsSubstring("--seed"));
    CHECK_THROWS_WITH(parsed({"--seed", "1"}), Catch::Matchers::ContainsSubstring("--levels"));
}

TEST_CASE("The old positional playtest arguments are refused", "[playtest][options]")
{
    CHECK_THROWS_WITH(parsed({"24", "5", "300"}), Catch::Matchers::ContainsSubstring("--seed"));
}

TEST_CASE("Playtest options must hold sensible numbers", "[playtest][options]")
{
    CHECK_THROWS_WITH(
        parsed({"--seed", "1", "--levels", "0"}),
        Catch::Matchers::ContainsSubstring("--levels must be 1 or more"));
    CHECK_THROWS_WITH(
        parsed({"--seed", "1", "--levels", "2", "--level", "0"}),
        Catch::Matchers::ContainsSubstring("--level must be 1 or more"));
    CHECK_THROWS_WITH(
        parsed({"--seed", "1", "--levels", "2", "--seconds", "0"}),
        Catch::Matchers::ContainsSubstring("--seconds must be positive"));
    CHECK_THROWS_WITH(
        parsed({"--seed", "one", "--levels", "2"}),
        Catch::Matchers::ContainsSubstring("--seed needs a number"));
    CHECK_THROWS_WITH(
        parsed({"--seed", "1", "--levels"}),
        Catch::Matchers::ContainsSubstring("--levels needs a value"));
}
