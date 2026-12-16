#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>

namespace advanced_platformer
{
    struct PlaytestOptions
    {
        std::uint32_t runSeed = 0;
        int levels = 0;
        int firstLevel = 1;
        float secondsPerLevel = 0.0F;
        std::optional<std::filesystem::path> assetDirectory;
        std::optional<std::filesystem::path> botDirectory;
        std::optional<std::filesystem::path> recordFile;
    };

    PlaytestOptions parsePlaytestOptions(std::span<char* const> arguments);
}
