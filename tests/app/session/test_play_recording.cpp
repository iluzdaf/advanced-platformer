#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "game.hpp"
#include "session/play_control.hpp"
#include "session/play_recording.hpp"
#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/timing/fixed_step.hpp"
#include "advanced_platformer/timing/frame_profile.hpp"
#include "support/fixed_step.hpp"
#include "support/fixture_game.hpp"
#include "support/json_document.hpp"

namespace
{
    constexpr int MaximumSimulationTicks = 12000;

    std::vector<std::string> recordedLines(const std::filesystem::path& path)
    {
        std::ifstream file(path);
        std::vector<std::string> lines;
        for (std::string line; std::getline(file, line);)
        {
            lines.push_back(line);
        }
        return lines;
    }

    std::string field(const std::string& line, const std::string& key)
    {
        return tests::dumpJson(tests::parseJson(line)[key]);
    }
}

TEST_CASE(
    "A recorded play writes a line for each level it ends and one when it is closed",
    "[app][play-recording]")
{
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "advanced_platformer_play_recording.jsonl";
    advanced_platformer::Game game = tests::fixtureGame("tests/fixtures/rooms/finish/pieces.json");
    advanced_platformer::PlayRecording recording =
        advanced_platformer::openPlayRecording(path, game, tests::FixedStepSeconds);
    advanced_platformer::InputIntentions intentions;
    intentions.direction.x = -1.0F;

    for (int tick = 0; tick < MaximumSimulationTicks && game.levelNumber() == 1; ++tick)
    {
        advanced_platformer::recordPlayStep(
            recording, game, intentions, tests::FixedStepSeconds, nullptr);
    }
    REQUIRE(game.levelNumber() == 2);
    advanced_platformer::closePlayRecording(recording, game);
    REQUIRE(recording.file.has_value());
    recording.file->close();

    const std::vector<std::string> lines = recordedLines(path);
    std::filesystem::remove(path);
    REQUIRE(lines.size() == 2);
    CHECK(field(lines[0], "level") == "1");
    CHECK(field(lines[0], "outcome") == "\"exit\"");
    CHECK(field(lines[1], "level") == "2");
    CHECK(field(lines[1], "outcome") == "\"quit\"");
}

TEST_CASE(
    "A recording moves on from a level the player is stuck on, like the runner",
    "[app][play-recording]")
{
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "advanced_platformer_play_recording_stuck.jsonl";
    advanced_platformer::Game game = tests::fixtureGame("tests/fixtures/rooms/finish/pieces.json");
    advanced_platformer::PlayRecording recording =
        advanced_platformer::openPlayRecording(path, game, tests::FixedStepSeconds);

    for (int tick = 0; tick < MaximumSimulationTicks && game.levelNumber() == 1; ++tick)
    {
        advanced_platformer::recordPlayStep(recording, game, {}, tests::FixedStepSeconds, nullptr);
        advanced_platformer::moveOnFromGivenUpLevel(recording, game, 300.0F);
    }
    REQUIRE(recording.file.has_value());
    recording.file->close();

    const std::vector<std::string> lines = recordedLines(path);
    std::filesystem::remove(path);
    REQUIRE(game.levelNumber() == 2);
    REQUIRE(lines.size() == 1);
    CHECK(field(lines[0], "level") == "1");
    CHECK(field(lines[0], "outcome") == "\"stuck\"");
    CHECK(recording.level.level.level == 2);
}

TEST_CASE(
    "A recording moves on from a level at the time limit, even without a file",
    "[app][play-recording]")
{
    advanced_platformer::Game game = tests::fixtureGame("tests/fixtures/rooms/finish/pieces.json");
    advanced_platformer::PlayRecording recording =
        advanced_platformer::openPlayRecording(std::nullopt, game, tests::FixedStepSeconds);
    advanced_platformer::InputIntentions intentions;
    intentions.direction.x = 1.0F;

    for (int tick = 0; tick < MaximumSimulationTicks && game.levelNumber() == 1; ++tick)
    {
        advanced_platformer::recordPlayStep(
            recording, game, intentions, tests::FixedStepSeconds, nullptr);
        advanced_platformer::moveOnFromGivenUpLevel(recording, game, 1.0F);
    }

    REQUIRE(game.levelNumber() == 2);
    CHECK_FALSE(recording.file.has_value());
    CHECK(recording.level.level.seconds == 0.0F);
}

TEST_CASE(
    "Play control steps the game through a recording when it has one",
    "[app][play-recording]")
{
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "advanced_platformer_play_control_recording.jsonl";
    advanced_platformer::Game game = tests::fixtureGame();
    advanced_platformer::PlayRecording recording =
        advanced_platformer::openPlayRecording(path, game, tests::FixedStepSeconds);
    advanced_platformer::FixedStep fixedStep;
    advanced_platformer::PlayControl play;
    advanced_platformer::FrameProfile profile;
    profile.frameSeconds = 3.5F * tests::FixedStepSeconds;

    play.advance(game, fixedStep, {}, profile, &recording);

    CHECK(recording.level.level.seconds == 3.0F * tests::FixedStepSeconds);
    REQUIRE(recording.file.has_value());
    recording.file->close();
    std::filesystem::remove(path);
}
