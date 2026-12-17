#pragma once

#include <cstdint>
#include <optional>

namespace advanced_platformer
{
    class Game;

    struct WatchedRun
    {
        std::uint32_t runSeed = 0;
        std::optional<int> levels;
    };

    WatchedRun watchRun(const Game& game, std::optional<int> levels);
    bool watchedRunEnded(const WatchedRun& run, const Game& game);
}
