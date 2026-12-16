#pragma once

#include <filesystem>
#include <fstream>

#include "playtest.hpp"

namespace advanced_platformer
{
    class Game;
    struct FrameProfile;
    struct InputIntentions;

    struct PlayRecording
    {
        std::ofstream file;
        LevelRecording level;
        float stepSeconds = 0.0F;
    };

    PlayRecording openPlayRecording(
        const std::filesystem::path& path,
        const Game& game,
        float stepSeconds);
    void recordPlayStep(
        PlayRecording& recording,
        Game& game,
        const InputIntentions& intentions,
        float deltaTime,
        FrameProfile* profile);
    void closePlayRecording(PlayRecording& recording, const Game& game);
}
