#include "session/watched_run.hpp"

#include <optional>

#include "game.hpp"

namespace advanced_platformer
{
    WatchedRun watchRun(const Game& game, std::optional<int> levels)
    {
        return {.runSeed = game.runSeed(), .levels = levels};
    }

    bool watchedRunEnded(const WatchedRun& run, const Game& game)
    {
        return game.runSeed() != run.runSeed ||
               (run.levels.has_value() && game.levelNumber() > *run.levels);
    }
}
