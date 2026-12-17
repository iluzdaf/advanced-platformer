#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <span>
#include <string>
#include <vector>

#include "launch_options.hpp"
#include "playtest.hpp"

namespace
{
    advanced_platformer::LaunchOptions parsed(std::initializer_list<const char*> options)
    {
        std::vector<std::string> text{"advanced_platformer"};
        text.insert(text.end(), options.begin(), options.end());
        std::vector<char*> arguments;
        arguments.reserve(text.size());
        for (std::string& argument : text)
        {
            arguments.push_back(argument.data());
        }
        return advanced_platformer::parseLaunchOptions(arguments);
    }
}

TEST_CASE("No launch options plays a random run as the player", "[app][launch-options]")
{
    const advanced_platformer::LaunchOptions options = parsed({});

    CHECK_FALSE(options.runSeed.has_value());
    CHECK_FALSE(options.assetDirectory.has_value());
    CHECK_FALSE(options.botDirectory.has_value());
    CHECK_FALSE(options.level.has_value());
}

TEST_CASE(
    "Launch options name the run seed, the bot and the level to watch",
    "[app][launch-options]")
{
    const advanced_platformer::LaunchOptions options =
        parsed({"--seed", "24", "--bot", "playtest/assets", "--level", "8", "--seconds", "240"});

    CHECK(options.runSeed == 24U);
    CHECK(options.botDirectory == std::filesystem::path("playtest/assets"));
    CHECK(options.level == 8);
    CHECK(options.secondsPerLevel == 240.0F);
}

TEST_CASE("A watched level gives earlier levels the runner's time limit", "[app][launch-options]")
{
    const advanced_platformer::LaunchOptions options =
        parsed({"--bot", "playtest/assets", "--level", "2"});

    CHECK(options.secondsPerLevel == advanced_platformer::DefaultPlaytestSecondsPerLevel);
}

TEST_CASE("Launch options name how many levels the watched run plays", "[app][launch-options]")
{
    const advanced_platformer::LaunchOptions options =
        parsed({"--seed", "24", "--bot", "playtest/assets", "--level", "4", "--levels", "10"});

    CHECK(options.levels == 10);
    CHECK_FALSE(parsed({"--bot", "playtest/assets"}).levels.has_value());
}

TEST_CASE(
    "Launch options name the content, the run seed and the level to play yourself",
    "[app][launch-options]")
{
    const advanced_platformer::LaunchOptions options =
        parsed({"--assets", "ab/A", "--seed", "24", "--level", "5"});

    CHECK(options.assetDirectory == std::filesystem::path("ab/A"));
    CHECK(options.runSeed == 24U);
    CHECK(options.level == 5);
    CHECK_FALSE(options.botDirectory.has_value());
}

TEST_CASE("Launch options name the file that records the play", "[app][launch-options]")
{
    const advanced_platformer::LaunchOptions options =
        parsed({"--assets", "ab/A", "--seed", "24", "--level", "5", "--record", "ab/A.jsonl"});

    CHECK(options.recordFile == std::filesystem::path("ab/A.jsonl"));
    CHECK_FALSE(parsed({}).recordFile.has_value());
}

TEST_CASE("A seed, the content or a bot can be given alone", "[app][launch-options]")
{
    CHECK(parsed({"--seed", "3"}).runSeed == 3U);
    CHECK(parsed({"--assets", "ab/B"}).assetDirectory == std::filesystem::path("ab/B"));
    CHECK(parsed({"--bot", "kept/bot"}).botDirectory == std::filesystem::path("kept/bot"));
}

TEST_CASE("Seconds per level need a bot and a level", "[app][launch-options]")
{
    REQUIRE_THROWS_WITH(
        parsed({"--bot", "playtest/assets", "--seconds", "240"}),
        "--seconds needs --bot and --level");
    REQUIRE_THROWS_WITH(
        parsed({"--level", "2", "--seconds", "240"}), "--seconds needs --bot and --level");
}

TEST_CASE("Levels need a bot and must reach the watched level", "[app][launch-options]")
{
    REQUIRE_THROWS_WITH(parsed({"--seed", "24", "--levels", "10"}), "--levels needs --bot");
    REQUIRE_THROWS_WITH(
        parsed({"--bot", "playtest/assets", "--level", "4", "--levels", "3"}),
        "--levels must reach the level to watch");
    REQUIRE_THROWS_WITH(
        parsed({"--bot", "playtest/assets", "--levels", "0"}),
        "--levels must reach the level to watch");
}

TEST_CASE("Launch options refuse values out of range", "[app][launch-options]")
{
    REQUIRE_THROWS_WITH(
        parsed({"--bot", "playtest/assets", "--level", "0"}), "--level must be 1 or more");
    REQUIRE_THROWS_WITH(
        parsed({"--bot", "playtest/assets", "--level", "2", "--seconds", "0"}),
        "--seconds must be positive");
}

TEST_CASE("Launch options refuse a value that is not a number", "[app][launch-options]")
{
    REQUIRE_THROWS_WITH(parsed({"--seed", "first"}), "--seed needs a number");
    REQUIRE_THROWS_WITH(parsed({"--seed", "-1"}), "--seed needs a number");
}

TEST_CASE("Launch options refuse a missing value", "[app][launch-options]")
{
    REQUIRE_THROWS_WITH(parsed({"--bot"}), "--bot needs a value");
}

TEST_CASE("Launch options refuse an unknown option", "[app][launch-options]")
{
    REQUIRE_THROWS_WITH(
        parsed({"--fast"}),
        "the arguments are [--seed <run seed>] [--assets <directory>] [--bot <directory>] "
        "[--level <level>] [--levels <levels>] [--seconds <seconds per level>] [--record <file>]");
}
