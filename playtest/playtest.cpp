#include "playtest.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glaze/glaze.hpp>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "content/actor_catalog.hpp"
#include "content/actor_definition.hpp"
#include "content/game_content.hpp"
#include "content/machine_catalog.hpp"
#include "content/npc_script_catalog.hpp"
#include "game.hpp"
#include "advanced_platformer/input/input_state.hpp"
#include "level/level_composition.hpp"
#include "lua_script_diagnostic.hpp"
#include "advanced_platformer/actor/actor.hpp"
#include "advanced_platformer/actor/actor_id.hpp"
#include "advanced_platformer/inventory/item_id.hpp"
#include "advanced_platformer/level/level_generator.hpp"
#include "advanced_platformer/math/aabb.hpp"
#include "advanced_platformer/math/coordinates.hpp"
#include "advanced_platformer/npc/npc.hpp"
#include "advanced_platformer/npc/npc_state_machine.hpp"
#include "advanced_platformer/physics/collision.hpp"
#include "advanced_platformer/world/level_exit.hpp"
#include "advanced_platformer/world/pickup.hpp"
#include "advanced_platformer/world/tile_map.hpp"
#include "advanced_platformer/world/world.hpp"

template <> struct glz::meta<advanced_platformer::Cell>
{
    using T = advanced_platformer::Cell;
    // NOLINTNEXTLINE(readability-identifier-naming)
    static constexpr auto value = glz::array(&T::x, &T::y);
};

namespace advanced_platformer
{
    struct LevelPlaytestJson
    {
        std::uint32_t runSeed = 0;
        int level = 0;
        std::uint32_t levelSeed = 0;
        std::string outcome;
        float seconds = 0.0F;
        std::map<std::string, int> damageByNearestNpc;
        std::map<std::string, int> damageByBotState;
        int healthLeft = 0;
        std::array<int, 2> endCell{};
        int pickupsPlaced = 0;
        int pickupsCollected = 0;
        std::vector<std::string> scriptErrors;
        std::vector<std::string> map;
        std::vector<PacingSample> pacing;
        std::map<std::string, std::map<std::string, NpcStateVisits>> npcStates;
        std::map<std::string, int> interactions;
        std::map<std::string, WeaponUse> weapons;
    };

    namespace
    {
        constexpr float BotNoticeDistance = 160.0F;
        constexpr float BotTargetMemorySeconds = 1.0F;
        constexpr const char* BotName = "bot";
    }

    GameContent playtestContent(GameContent content, const std::filesystem::path& botDirectory)
    {
        const MachineCatalog botMachines = loadMachineCatalog(botDirectory / "machines.json");
        for (const auto& [name, machine] : botMachines)
        {
            content.gameCatalogs.machines[name] = machine;
        }
        loadNpcActivityScripts(content.npcScripts, botMachines, botDirectory);

        ActorCatalog& actors = content.gameCatalogs.actors;
        ActorDefinition bot = actorDefinition(actors, actors.player);
        bot.senses = NpcSenses{
            .noticeDistance = BotNoticeDistance, .targetMemoryDuration = BotTargetMemorySeconds};
        bot.machine = BotName;
        validateActorDefinition(
            bot, content.gameCatalogs.animations, content.gameCatalogs.machines);
        actors.definitions[BotName] = std::move(bot);
        actors.player = BotName;
        return content;
    }

    namespace
    {
        constexpr float StuckSeconds = 15.0F;

        struct StateVisit
        {
            std::string npc;
            std::string state;
            std::size_t active = 0;
            float elapsed = 0.0F;
            glm::vec2 start{};
            float seconds = 0.0F;
            float farthest = 0.0F;
            bool nearBot = false;
        };

        constexpr float HitIntoHazardSeconds = 1.5F;

        struct ActorHurt
        {
            int health = 0;
            std::optional<float> hitByActorAt;
        };

        struct PlaytestWatch
        {
            int lastHealth = 0;
            std::unordered_map<Cell, float, CellHash> lastVisitSeconds;
            float secondsSinceProgress = 0.0F;
            int steps = 0;
            int damageSinceSample = 0;
            std::vector<ActorId> targeting;
            std::vector<NpcNotice> noticedSinceSample;
            std::map<std::size_t, std::string> pickupsLeft;
            std::vector<std::string> collectedSinceSample;
            std::map<std::uint32_t, StateVisit> stateVisits;
            std::map<std::uint32_t, ActorHurt> hurt;
            std::vector<Interaction> interactionsSinceSample;
            std::vector<std::string> botStatesSinceSample;
            int breakableTiles = 0;
            std::optional<ItemId> equipped;
            int ammo = 0;
        };

        const Actor& playerOf(const GameLevel& level)
        {
            const Actor* player = level.world.findActor(level.world.playerId());
            if (player == nullptr)
            {
                throw std::logic_error("A playtest needs a player");
            }
            return *player;
        }

        int healthOf(const Actor& player)
        {
            if (!player.health.has_value())
            {
                throw std::logic_error("A playtest needs a player with health");
            }
            return player.health->current;
        }

        std::string nearestNpcName(const GameLevel& level, const Actor& player)
        {
            const glm::vec2 center = centerOf(player.body.bounds);
            std::string nearest = "unknown";
            float nearestDistance = std::numeric_limits<float>::max();
            for (const Actor& actor : level.world.actors())
            {
                if (actor.id == player.id || actor.definitionName.empty() ||
                    actor.life != LifeState::Alive)
                {
                    continue;
                }
                const float distance = glm::distance(center, centerOf(actor.body.bounds));
                if (distance < nearestDistance)
                {
                    nearestDistance = distance;
                    nearest = actor.definitionName;
                }
            }
            return nearest;
        }

        std::string botStateName(const Actor& player)
        {
            return player.machine.has_value() ? activeNpcMachineState(*player.machine).name
                                              : "none";
        }

        bool targetsPlayer(const Actor& actor, const Actor& player)
        {
            return actor.id != player.id && actor.life == LifeState::Alive &&
                   !actor.definitionName.empty() && actor.brain.has_value() &&
                   actor.brain->target == player.id;
        }

        int npcsTargeting(const GameLevel& level, const Actor& player)
        {
            return static_cast<int>(std::ranges::count_if(
                level.world.actors(),
                [&](const Actor& actor) { return targetsPlayer(actor, player); }));
        }

        void observeNotices(PlaytestWatch& watch, const GameLevel& level, const Actor& player)
        {
            std::vector<ActorId> targeting;
            for (const Actor& actor : level.world.actors())
            {
                if (!targetsPlayer(actor, player))
                {
                    continue;
                }
                targeting.push_back(actor.id);
                if (std::ranges::find(watch.targeting, actor.id) == watch.targeting.end())
                {
                    const float cells =
                        glm::distance(centerOf(player.body.bounds), centerOf(actor.body.bounds)) /
                        static_cast<float>(level.map.tileSize());
                    watch.noticedSinceSample.push_back(
                        {.npc = actor.definitionName, .cells = std::round(cells * 10.0F) / 10.0F});
                }
            }
            watch.targeting = std::move(targeting);
        }

        bool nearPlayer(const Actor& actor, const Actor& player)
        {
            return actor.id != player.id && actor.life == LifeState::Alive &&
                   !actor.definitionName.empty() &&
                   glm::distance(centerOf(player.body.bounds), centerOf(actor.body.bounds)) <=
                       BotNoticeDistance;
        }

        float tenthsOfCells(float pixels, int tileSize)
        {
            return std::round(pixels / static_cast<float>(tileSize) * 10.0F) / 10.0F;
        }

        std::vector<NpcNearby> npcsNearby(const GameLevel& level, const Actor& player)
        {
            const glm::vec2 center = centerOf(player.body.bounds);
            std::vector<NpcNearby> nearby;
            for (const Actor& actor : level.world.actors())
            {
                if (!nearPlayer(actor, player))
                {
                    continue;
                }
                const glm::vec2 offset = centerOf(actor.body.bounds) - center;
                nearby.push_back(
                    {.npc = actor.definitionName,
                     .state = actor.machine.has_value() ? activeNpcMachineState(*actor.machine).name
                                                        : "",
                     .right = tenthsOfCells(offset.x, level.map.tileSize()),
                     .above = tenthsOfCells(-offset.y, level.map.tileSize())});
            }
            return nearby;
        }

        std::string pieceAt(const GameLevel& level, Cell cell)
        {
            for (const GeneratedRoom& room : level.rooms)
            {
                if (contains(room.size, {cell.x - room.origin.x, cell.y - room.origin.y}))
                {
                    return room.piece;
                }
            }
            return "";
        }

        PacingSample pacingSample(const GameLevel& level, const Actor& player, float seconds)
        {
            const Cell cell = cellAtFeet(level.map.tileSize(), feetOf(player.body.bounds));
            std::vector<NpcNearby> npcs = npcsNearby(level, player);
            const int near = static_cast<int>(npcs.size());
            return {
                .seconds = seconds,
                .health = healthOf(player),
                .npcsNear = near,
                .npcsTargeting = npcsTargeting(level, player),
                .npcs = std::move(npcs),
                .piece = pieceAt(level, cell),
                .cell = cell};
        }
    }

    namespace
    {
        std::string scriptErrorText(const LuaScriptDiagnostic& diagnostic)
        {
            return std::format(
                "{} {} {}: {}",
                diagnostic.script,
                diagnostic.activity,
                diagnostic.hook,
                diagnostic.message);
        }
    }

    namespace
    {
        void recordScriptErrors(Game& game, LevelPlaytest& result)
        {
            for (const LuaScriptDiagnostic& diagnostic : game.takeScriptDiagnostics())
            {
                if (diagnostic.kind != LuaScriptDiagnosticKind::Error)
                {
                    continue;
                }
                std::string text = scriptErrorText(diagnostic);
                if (std::ranges::find(result.scriptErrors, text) == result.scriptErrors.end())
                {
                    result.scriptErrors.push_back(std::move(text));
                }
            }
        }
    }

    namespace
    {
        std::map<std::size_t, std::string> placedPickupsLeft(const GameLevel& level)
        {
            std::map<std::size_t, std::string> left;
            for (const Pickup& pickup : level.world.pickups())
            {
                if (pickup.placement.has_value())
                {
                    left.emplace(
                        *pickup.placement, level.world.itemDefinition(pickup.stack.item).name);
                }
            }
            return left;
        }
    }

    namespace
    {
        void closeStateVisit(const StateVisit& visit, int tileSize, LevelPlaytest& result)
        {
            if (!visit.nearBot)
            {
                return;
            }
            NpcStateVisits& visits = result.npcStates[visit.npc][visit.state];
            ++visits.visits;
            visits.seconds += visit.seconds;
            visits.reach += visit.farthest / static_cast<float>(tileSize);
        }

        void closeStateVisits(PlaytestWatch& watch, int tileSize, LevelPlaytest& result)
        {
            for (const auto& [id, visit] : watch.stateVisits)
            {
                closeStateVisit(visit, tileSize, result);
            }
            watch.stateVisits.clear();
        }

        void observeStates(
            PlaytestWatch& watch,
            const GameLevel& level,
            const Actor& player,
            float stepSeconds,
            LevelPlaytest& result)
        {
            std::map<std::uint32_t, StateVisit> visits;
            for (const Actor& actor : level.world.actors())
            {
                if (actor.id == player.id || actor.definitionName.empty() ||
                    actor.life != LifeState::Alive || !actor.machine.has_value())
                {
                    continue;
                }
                const NpcMachine& machine = *actor.machine;
                const glm::vec2 center = centerOf(actor.body.bounds);
                auto open = watch.stateVisits.find(actor.id.value);
                if (open != watch.stateVisits.end() &&
                    (open->second.active != machine.active ||
                     machine.stateElapsed < open->second.elapsed))
                {
                    closeStateVisit(open->second, level.map.tileSize(), result);
                    watch.stateVisits.erase(open);
                    open = watch.stateVisits.end();
                }
                StateVisit visit = open != watch.stateVisits.end()
                                       ? open->second
                                       : StateVisit{
                                             .npc = actor.definitionName,
                                             .state = activeNpcMachineState(machine).name,
                                             .active = machine.active,
                                             .start = center};
                visit.seconds += stepSeconds;
                visit.elapsed = machine.stateElapsed;
                visit.farthest = std::max(visit.farthest, glm::distance(visit.start, center));
                visit.nearBot = visit.nearBot || nearPlayer(actor, player);
                visits.emplace(actor.id.value, std::move(visit));
            }
            for (const auto& [id, visit] : watch.stateVisits)
            {
                if (!visits.contains(id))
                {
                    closeStateVisit(visit, level.map.tileSize(), result);
                }
            }
            watch.stateVisits = std::move(visits);
        }

        std::string actorName(const Actor& actor)
        {
            return actor.definitionName.empty() ? "unknown" : actor.definitionName;
        }

        void recordInteraction(PlaytestWatch& watch, LevelPlaytest& result, Interaction interaction)
        {
            ++result.interactions[interaction.kind];
            watch.interactionsSinceSample.push_back(std::move(interaction));
        }

        void observeHurt(
            PlaytestWatch& watch,
            const GameLevel& level,
            float now,
            LevelPlaytest& result)
        {
            const ActorId playerId = level.world.playerId();
            std::map<std::uint32_t, ActorHurt> hurt;
            for (const Actor& actor : level.world.actors())
            {
                if (!actor.health.has_value())
                {
                    continue;
                }
                ActorHurt state = watch.hurt.contains(actor.id.value)
                                      ? watch.hurt.at(actor.id.value)
                                      : ActorHurt{.health = actor.health->current};
                if (actor.health->current < state.health)
                {
                    const Actor* attacker = actor.lastDamageSource.has_value()
                                                ? level.world.findActor(*actor.lastDamageSource)
                                                : nullptr;
                    if (attacker != nullptr && attacker->id == playerId && actor.id != playerId)
                    {
                        WeaponUse& use =
                            result.weapons
                                [actor.lastDamageWeapon.has_value()
                                     ? level.world.itemDefinition(*actor.lastDamageWeapon).name
                                     : "melee"];
                        ++use.hits;
                        use.damage += state.health - actor.health->current;
                        use.kills += actor.health->current == 0 ? 1 : 0;
                    }
                    if (attacker != nullptr)
                    {
                        state.hitByActorAt = now;
                        if (actor.id != playerId && attacker->id != playerId &&
                            attacker->id != actor.id)
                        {
                            recordInteraction(
                                watch,
                                result,
                                {.kind = "enemyHitEnemy",
                                 .actor = actorName(actor),
                                 .by = actorName(*attacker)});
                        }
                    }
                    else if (touchDamageOverlapping(level.map, actor.body.bounds).has_value())
                    {
                        const bool knocked = state.hitByActorAt.has_value() &&
                                             now - *state.hitByActorAt <= HitIntoHazardSeconds;
                        recordInteraction(
                            watch,
                            result,
                            {.kind = knocked ? "hitIntoHazard" : "hazardHit",
                             .actor = actor.id == playerId ? "player" : actorName(actor),
                             .by = "hazard"});
                    }
                }
                state.health = actor.health->current;
                hurt.emplace(actor.id.value, state);
            }
            watch.hurt = std::move(hurt);
        }

        int breakableTiles(const TileMap& map)
        {
            int count = 0;
            for (int y = 0; y < map.height(); ++y)
            {
                for (int x = 0; x < map.width(); ++x)
                {
                    count += map.definitionAt({x, y}).breaksIntoTileId.has_value() ? 1 : 0;
                }
            }
            return count;
        }

        void observeBrokenTiles(PlaytestWatch& watch, const GameLevel& level, LevelPlaytest& result)
        {
            const int left = breakableTiles(level.map);
            for (int broken = left; broken < watch.breakableTiles; ++broken)
            {
                recordInteraction(
                    watch, result, {.kind = "tileBroken", .actor = "tile", .by = "shot"});
            }
            watch.breakableTiles = left;
        }

        int ammoOf(const GameLevel& level, const Actor& player, std::optional<ItemId> weapon)
        {
            if (!weapon.has_value() || !player.inventory.has_value())
            {
                return 0;
            }
            const std::optional<ItemId> ammo = level.world.itemDefinition(*weapon).ammo;
            return ammo.has_value() ? player.inventory->count(*ammo) : 0;
        }

        void observeShots(
            PlaytestWatch& watch,
            const GameLevel& level,
            const Actor& player,
            LevelPlaytest& result)
        {
            const int ammo = ammoOf(level, player, player.equippedWeapon);
            if (player.equippedWeapon.has_value() && player.equippedWeapon == watch.equipped &&
                ammo < watch.ammo)
            {
                result.weapons[level.world.itemDefinition(*player.equippedWeapon).name].shots +=
                    watch.ammo - ammo;
            }
            watch.equipped = player.equippedWeapon;
            watch.ammo = ammo;
        }

        void noteBotState(PlaytestWatch& watch, const std::string& botState)
        {
            if (watch.botStatesSinceSample.empty() || watch.botStatesSinceSample.back() != botState)
            {
                watch.botStatesSinceSample.push_back(botState);
            }
        }

        void observeStep(
            PlaytestWatch& watch,
            const GameLevel& level,
            const std::string& botState,
            float stepSeconds,
            LevelPlaytest& result)
        {
            const Actor& player = playerOf(level);
            const int health = healthOf(player);
            noteBotState(watch, botState);
            if (health < watch.lastHealth)
            {
                result.damageByNearestNpc[nearestNpcName(level, player)] +=
                    watch.lastHealth - health;
                result.damageByBotState[botState] += watch.lastHealth - health;
                watch.damageSinceSample += watch.lastHealth - health;
            }
            watch.lastHealth = health;
            observeShots(watch, level, player, result);
            observeNotices(watch, level, player);
            observeStates(watch, level, player, stepSeconds, result);
            observeHurt(watch, level, static_cast<float>(watch.steps) * stepSeconds, result);

            const glm::vec2 feet = feetOf(player.body.bounds);
            const Cell cell = cellAtFeet(level.map.tileSize(), feet);
            const float now = static_cast<float>(watch.steps) * stepSeconds;
            const auto [visit, firstVisit] = watch.lastVisitSeconds.try_emplace(cell, now);
            if (firstVisit || now - visit->second >= StuckSeconds)
            {
                watch.secondsSinceProgress = 0.0F;
            }
            else
            {
                watch.secondsSinceProgress += stepSeconds;
            }
            visit->second = now;

            result.healthLeft = health;
            result.endCell = cell;
            std::map<std::size_t, std::string> pickupsLeft = placedPickupsLeft(level);
            for (const auto& [placement, item] : watch.pickupsLeft)
            {
                if (!pickupsLeft.contains(placement))
                {
                    watch.collectedSinceSample.push_back(item);
                }
            }
            watch.pickupsLeft = std::move(pickupsLeft);
            result.pickupsCollected =
                result.pickupsPlaced - static_cast<int>(watch.pickupsLeft.size());
        }
    }

    namespace
    {
        float watchedSeconds(const PlaytestWatch& watch, float stepSeconds)
        {
            const double seconds = static_cast<double>(watch.steps) * stepSeconds;
            return static_cast<float>(std::round(seconds * 1000.0) / 1000.0);
        }

        void recordPacing(
            PlaytestWatch& watch,
            const GameLevel& level,
            float stepSeconds,
            LevelPlaytest& result)
        {
            PacingSample sample =
                pacingSample(level, playerOf(level), watchedSeconds(watch, stepSeconds));
            sample.damage = std::exchange(watch.damageSinceSample, 0);
            sample.noticed = std::exchange(watch.noticedSinceSample, {});
            sample.collected = std::exchange(watch.collectedSinceSample, {});
            observeBrokenTiles(watch, level, result);
            sample.interactions = std::exchange(watch.interactionsSinceSample, {});
            sample.botStates = std::exchange(watch.botStatesSinceSample, {});
            result.pacing.push_back(std::move(sample));
        }
    }

    namespace
    {
        constexpr float PacingSeconds = 0.5F;

        char tileLetter(const TileDefinition& tile)
        {
            if (tile.touchDamage.has_value())
            {
                return '^';
            }
            if (tile.breaksIntoTileId.has_value())
            {
                return 'X';
            }
            if (tile.blocksMovement)
            {
                return '#';
            }
            return tile.blocksSight ? 'G' : '.';
        }

        std::vector<std::string> levelMap(const TileMap& map)
        {
            std::vector<std::string> rows(
                static_cast<std::size_t>(map.height()),
                std::string(static_cast<std::size_t>(map.width()), '.'));
            for (int y = 0; y < map.height(); ++y)
            {
                for (int x = 0; x < map.width(); ++x)
                {
                    rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] =
                        tileLetter(map.definitionAt({x, y}));
                }
            }
            return rows;
        }
    }

    struct LevelRecordingState
    {
        PlaytestWatch watch;
        int stepsPerSample = 1;
        bool sampledThisStep = false;
        std::uint32_t runSeed = 0;
        int levelNumber = 0;
    };

    LevelRecording startLevelRecording(const Game& game, float stepSeconds)
    {
        const GameLevel& level = game.currentLevel();
        LevelRecording recording{
            .level =
                {.runSeed = game.runSeed(),
                 .level = game.levelNumber(),
                 .levelSeed = game.levelSeed(),
                 .pickupsPlaced = static_cast<int>(level.pickupPlacementIds.size()),
                 .map = levelMap(level.map)},
            .state = std::make_shared<LevelRecordingState>()};
        LevelRecordingState& state = *recording.state;
        state.stepsPerSample =
            std::max(1, static_cast<int>(std::lround(PacingSeconds / stepSeconds)));
        state.runSeed = game.runSeed();
        state.levelNumber = game.levelNumber();
        PlaytestWatch& watch = state.watch;
        watch.lastHealth = healthOf(playerOf(level));
        watch.pickupsLeft = placedPickupsLeft(level);
        watch.breakableTiles = breakableTiles(level.map);
        observeStep(watch, level, botStateName(playerOf(level)), 0.0F, recording.level);
        recordPacing(watch, level, stepSeconds, recording.level);
        state.sampledThisStep = true;
        return recording;
    }

    namespace
    {
        LevelPlaytest endedLevel(
            LevelRecording& recording,
            PlaytestOutcome outcome,
            PacingSample last,
            float stepSeconds,
            int tileSize)
        {
            PlaytestWatch& watch = recording.state->watch;
            LevelPlaytest result = std::move(recording.level);
            result.outcome = outcome;
            last.seconds = watchedSeconds(watch, stepSeconds);
            last.noticed = std::move(watch.noticedSinceSample);
            last.collected = std::move(watch.collectedSinceSample);
            last.interactions = std::move(watch.interactionsSinceSample);
            last.botStates = std::move(watch.botStatesSinceSample);
            result.pacing.push_back(std::move(last));
            closeStateVisits(watch, tileSize, result);
            return result;
        }
    }

    std::optional<LevelPlaytest> recordedUpdate(
        LevelRecording& recording,
        Game& game,
        const InputIntentions& intentions,
        float stepSeconds,
        FrameProfile* profile)
    {
        LevelRecordingState& state = *recording.state;
        PlaytestWatch& watch = state.watch;
        LevelPlaytest& result = recording.level;
        const int tileSize = game.currentLevel().map.tileSize();
        const Actor& player = playerOf(game.currentLevel());
        const std::string nearest = nearestNpcName(game.currentLevel(), player);
        const std::string botState = botStateName(player);
        const int healthBefore = healthOf(player);
        PacingSample last = pacingSample(game.currentLevel(), player, 0.0F);

        game.update(intentions, stepSeconds, profile);
        result.seconds += stepSeconds;
        ++watch.steps;
        state.sampledThisStep = false;
        noteBotState(watch, botState);

        if (game.runSeed() != state.runSeed)
        {
            result.damageByNearestNpc[nearest] += healthBefore;
            result.damageByBotState[botState] += healthBefore;
            result.healthLeft = 0;
            last.health = 0;
            last.damage = watch.damageSinceSample + healthBefore;
            LevelPlaytest ended = endedLevel(
                recording, PlaytestOutcome::Defeated, std::move(last), stepSeconds, tileSize);
            recording = startLevelRecording(game, stepSeconds);
            return ended;
        }
        if (game.levelNumber() != state.levelNumber)
        {
            last.damage = watch.damageSinceSample;
            LevelPlaytest ended = endedLevel(
                recording, PlaytestOutcome::Exit, std::move(last), stepSeconds, tileSize);
            recording = startLevelRecording(game, stepSeconds);
            return ended;
        }
        observeStep(watch, game.currentLevel(), botState, stepSeconds, result);
        if (watch.steps % state.stepsPerSample == 0)
        {
            recordPacing(watch, game.currentLevel(), stepSeconds, result);
            state.sampledThisStep = true;
        }
        return std::nullopt;
    }

    LevelPlaytest finishLevelRecording(
        LevelRecording& recording,
        const Game& game,
        PlaytestOutcome outcome,
        float stepSeconds)
    {
        LevelRecordingState& state = *recording.state;
        if (outcome != PlaytestOutcome::Timeout && !state.sampledThisStep)
        {
            recordPacing(state.watch, game.currentLevel(), stepSeconds, recording.level);
        }
        LevelPlaytest result = std::move(recording.level);
        result.outcome = outcome;
        closeStateVisits(state.watch, game.currentLevel().map.tileSize(), result);
        return result;
    }

    std::optional<PlaytestOutcome> givenUpOutcome(
        const LevelRecording& recording,
        float secondsPerLevel)
    {
        if (recording.state->watch.secondsSinceProgress >= StuckSeconds)
        {
            return PlaytestOutcome::Stuck;
        }
        if (recording.level.seconds >= secondsPerLevel)
        {
            return PlaytestOutcome::Timeout;
        }
        return std::nullopt;
    }

    namespace
    {
        LevelPlaytest playtestLevel(Game& game, float secondsPerLevel, float stepSeconds)
        {
            LevelRecording recording = startLevelRecording(game, stepSeconds);
            std::optional<PlaytestOutcome> givenUp;
            while (!givenUp.has_value())
            {
                std::optional<LevelPlaytest> ended =
                    recordedUpdate(recording, game, {}, stepSeconds);
                game.takeSounds();
                LevelPlaytest& result = ended.has_value() ? *ended : recording.level;
                recordScriptErrors(game, result);
                if (ended.has_value())
                {
                    return std::move(*ended);
                }
                givenUp = givenUpOutcome(recording, secondsPerLevel);
            }
            return finishLevelRecording(recording, game, *givenUp, stepSeconds);
        }
    }

    std::vector<LevelPlaytest> playtestRun(
        Game& game,
        int levels,
        float secondsPerLevel,
        float stepSeconds)
    {
        std::vector<LevelPlaytest> results;
        for (int played = 0; played < levels; ++played)
        {
            results.push_back(playtestLevel(game, secondsPerLevel, stepSeconds));
            const PlaytestOutcome outcome = results.back().outcome;
            if (outcome == PlaytestOutcome::Defeated)
            {
                break;
            }
            if (outcome != PlaytestOutcome::Exit)
            {
                game.changeLevel(LevelChange::NextLevel);
            }
        }
        return results;
    }

    void playtestUntilLevel(Game& game, int level, float secondsPerLevel, float stepSeconds)
    {
        if (level < 1)
        {
            throw std::invalid_argument("The level to play until must be 1 or more");
        }
        const std::vector<LevelPlaytest> played =
            playtestRun(game, level - 1, secondsPerLevel, stepSeconds);
        if (!played.empty() && played.back().outcome == PlaytestOutcome::Defeated)
        {
            throw std::runtime_error(
                std::format(
                    "The bot was defeated on level {} of run seed {}, before level {}",
                    played.back().level,
                    played.back().runSeed,
                    level));
        }
    }

    namespace
    {
        std::string_view outcomeName(PlaytestOutcome outcome)
        {
            switch (outcome)
            {
            case PlaytestOutcome::Exit:
                return "exit";
            case PlaytestOutcome::Defeated:
                return "defeated";
            case PlaytestOutcome::Stuck:
                return "stuck";
            case PlaytestOutcome::Timeout:
                return "timeout";
            case PlaytestOutcome::Quit:
                return "quit";
            }
            return "timeout";
        }
    }

    std::string formatLevelPlaytest(const LevelPlaytest& level)
    {
        const LevelPlaytestJson json{
            .runSeed = level.runSeed,
            .level = level.level,
            .levelSeed = level.levelSeed,
            .outcome = std::string(outcomeName(level.outcome)),
            .seconds = level.seconds,
            .damageByNearestNpc = level.damageByNearestNpc,
            .damageByBotState = level.damageByBotState,
            .healthLeft = level.healthLeft,
            .endCell = {level.endCell.x, level.endCell.y},
            .pickupsPlaced = level.pickupsPlaced,
            .pickupsCollected = level.pickupsCollected,
            .scriptErrors = level.scriptErrors,
            .map = level.map,
            .pacing = level.pacing,
            .npcStates = level.npcStates,
            .interactions = level.interactions,
            .weapons = level.weapons};
        std::string text;
        if (const auto error = glz::write_json(json, text))
        {
            throw std::runtime_error("The playtest could not write its level report");
        }
        return text;
    }
}
