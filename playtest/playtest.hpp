#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "advanced_platformer/math/coordinates.hpp"

namespace advanced_platformer
{
    class Game;
    struct FrameProfile;
    struct GameContent;
    struct InputIntentions;

    constexpr float DefaultPlaytestSecondsPerLevel = 120.0F;

    enum class PlaytestOutcome : std::uint8_t
    {
        Exit,
        Defeated,
        Stuck,
        Timeout,
        Quit
    };

    struct NpcNotice
    {
        std::string npc;
        float cells = 0.0F;
    };

    struct NpcNearby
    {
        std::string npc;
        std::string state;
        float right = 0.0F;
        float above = 0.0F;
    };

    struct Interaction
    {
        std::string kind;
        std::string actor;
        std::string by;
    };

    struct PacingSample
    {
        float seconds = 0.0F;
        int health = 0;
        int damage = 0;
        int npcsNear = 0;
        int npcsTargeting = 0;
        std::vector<NpcNearby> npcs;
        std::vector<NpcNotice> noticed;
        std::vector<std::string> collected;
        std::vector<Interaction> interactions;
        std::vector<std::string> botStates;
        std::string piece;
        Cell cell;
    };

    struct NpcStateVisits
    {
        int visits = 0;
        float seconds = 0.0F;
        float reach = 0.0F;
    };

    struct WeaponUse
    {
        int shots = 0;
        int hits = 0;
        int damage = 0;
        int kills = 0;
    };

    struct LevelPlaytest
    {
        std::uint32_t runSeed = 0;
        int level = 0;
        std::uint32_t levelSeed = 0;
        PlaytestOutcome outcome = PlaytestOutcome::Timeout;
        float seconds = 0.0F;
        std::map<std::string, int> damageByNearestNpc;
        std::map<std::string, int> damageByBotState;
        int healthLeft = 0;
        Cell endCell;
        int pickupsPlaced = 0;
        int pickupsCollected = 0;
        std::vector<std::string> scriptErrors;
        std::vector<std::string> map;
        std::vector<PacingSample> pacing;
        std::map<std::string, std::map<std::string, NpcStateVisits>> npcStates;
        std::map<std::string, int> interactions;
        std::map<std::string, WeaponUse> weapons;
    };

    struct LevelRecordingState;

    struct LevelRecording
    {
        LevelPlaytest level;
        std::shared_ptr<LevelRecordingState> state;
    };

    GameContent playtestContent(GameContent content, const std::filesystem::path& botDirectory);
    LevelRecording startLevelRecording(const Game& game, float stepSeconds);
    std::optional<LevelPlaytest> recordedUpdate(
        LevelRecording& recording,
        Game& game,
        const InputIntentions& intentions,
        float stepSeconds,
        FrameProfile* profile = nullptr);
    LevelPlaytest finishLevelRecording(
        LevelRecording& recording,
        const Game& game,
        PlaytestOutcome outcome,
        float stepSeconds);
    std::optional<PlaytestOutcome> givenUpOutcome(
        const LevelRecording& recording,
        float secondsPerLevel);
    std::vector<LevelPlaytest> playtestRun(
        Game& game,
        int levels,
        float secondsPerLevel,
        float stepSeconds);
    void playtestUntilLevel(Game& game, int level, float secondsPerLevel, float stepSeconds);
    std::string formatLevelPlaytest(const LevelPlaytest& level);
}
