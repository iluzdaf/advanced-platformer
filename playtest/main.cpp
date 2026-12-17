#include <cstddef>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "content/game_content.hpp"
#include "game.hpp"
#include "level/level_composition.hpp"
#include "playtest.hpp"
#include "playtest_options.hpp"
#include "advanced_platformer/timing/fixed_step.hpp"

namespace
{
#ifdef ADVANCED_PLATFORMER_SOURCE_ASSETS
    constexpr const char* AssetDirectory = ADVANCED_PLATFORMER_SOURCE_ASSETS;
#else
    constexpr const char* AssetDirectory = "assets";
#endif
#ifdef ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS
    constexpr const char* PlaytestAssetDirectory = ADVANCED_PLATFORMER_SOURCE_PLAYTEST_ASSETS;
#else
    constexpr const char* PlaytestAssetDirectory = "playtest/assets";
#endif

    int runPlaytest(std::span<char*> arguments)
    {
        const advanced_platformer::PlaytestOptions options =
            advanced_platformer::parsePlaytestOptions(arguments);
        constexpr auto StepSeconds = static_cast<float>(advanced_platformer::FixedDeltaSeconds);
        advanced_platformer::GameContent content = advanced_platformer::playtestContent(
            advanced_platformer::loadGameContent(options.assetDirectory.value_or(AssetDirectory)),
            options.botDirectory.value_or(PlaytestAssetDirectory));
        advanced_platformer::validateRoomPieces(content.gameCatalogs, StepSeconds);
        advanced_platformer::Game game{
            0,
            std::move(content.gameCatalogs),
            std::move(content.npcScripts),
            std::move(content.presentation),
            StepSeconds,
            options.runSeed,
            options.firstLevel};
        std::ofstream recordFile;
        if (options.recordFile.has_value())
        {
            recordFile.open(*options.recordFile);
            if (!recordFile)
            {
                throw std::runtime_error(
                    "Could not open " + options.recordFile->string() + " to record the playtest");
            }
        }
        std::ostream& output = options.recordFile.has_value() ? recordFile : std::cout;
        for (const advanced_platformer::LevelPlaytest& level : advanced_platformer::playtestRun(
                 game, options.levels, options.secondsPerLevel, StepSeconds))
        {
            output << advanced_platformer::formatLevelPlaytest(level) << '\n';
        }
        return EXIT_SUCCESS;
    }
}

int main(int argc, char** argv)
{
    try
    {
        return runPlaytest({argv, static_cast<std::size_t>(argc)});
    }
    catch (const std::exception& error)
    {
        std::cerr << "The playtest stopped: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
