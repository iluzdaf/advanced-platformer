#include "session/play_recording.hpp"

#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>

#include "game.hpp"
#include "playtest.hpp"
#include "advanced_platformer/input/input_state.hpp"
#include "advanced_platformer/timing/frame_profile.hpp"

namespace advanced_platformer
{
    namespace
    {
        void writeLevel(PlayRecording& recording, const LevelPlaytest& level)
        {
            if (!recording.file.has_value())
            {
                return;
            }
            *recording.file << formatLevelPlaytest(level) << '\n';
            recording.file->flush();
        }

        bool recordingCurrentLevel(const PlayRecording& recording, const Game& game)
        {
            return recording.level.level.runSeed == game.runSeed() &&
                   recording.level.level.level == game.levelNumber() &&
                   recording.level.level.levelSeed == game.levelSeed();
        }
    }

    PlayRecording openPlayRecording(
        const std::optional<std::filesystem::path>& path,
        const Game& game,
        float stepSeconds)
    {
        PlayRecording recording{
            .file = path.has_value() ? std::optional<std::ofstream>(std::ofstream(*path))
                                     : std::nullopt,
            .level = startLevelRecording(game, stepSeconds),
            .stepSeconds = stepSeconds};
        if (recording.file.has_value() && !*recording.file)
        {
            throw std::runtime_error("Could not open " + path->string() + " to record play");
        }
        return recording;
    }

    void recordPlayStep(
        PlayRecording& recording,
        Game& game,
        const InputIntentions& intentions,
        float deltaTime,
        FrameProfile* profile)
    {
        if (!recordingCurrentLevel(recording, game))
        {
            recording.level = startLevelRecording(game, recording.stepSeconds);
        }
        const std::optional<LevelPlaytest> ended =
            recordedUpdate(recording.level, game, intentions, deltaTime, profile);
        if (ended.has_value())
        {
            writeLevel(recording, *ended);
        }
    }

    void moveOnFromGivenUpLevel(PlayRecording& recording, Game& game, float secondsPerLevel)
    {
        if (!recordingCurrentLevel(recording, game))
        {
            return;
        }
        const std::optional<PlaytestOutcome> givenUp =
            givenUpOutcome(recording.level, secondsPerLevel);
        if (!givenUp.has_value())
        {
            return;
        }
        writeLevel(
            recording,
            finishLevelRecording(recording.level, game, *givenUp, recording.stepSeconds));
        game.changeLevel(LevelChange::NextLevel);
        recording.level = startLevelRecording(game, recording.stepSeconds);
    }

    void closePlayRecording(PlayRecording& recording, const Game& game)
    {
        writeLevel(
            recording,
            finishLevelRecording(
                recording.level, game, PlaytestOutcome::Quit, recording.stepSeconds));
    }
}
