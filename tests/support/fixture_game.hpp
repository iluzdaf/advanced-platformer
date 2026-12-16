#pragma once

#include <cstdint>
#include <utility>

#include "content/game_content.hpp"
#include "advanced_platformer/level/room_pieces.hpp"
#include "content/room_pieces.hpp"
#include "game.hpp"
#include "support/fixed_step.hpp"

namespace tests
{
    constexpr const char* FixturePieces = "tests/fixtures/catalogs/pieces.json";

    inline advanced_platformer::GameContent fixtureContent(const char* pieces = FixturePieces)
    {
        advanced_platformer::GameContent content =
            advanced_platformer::loadGameContent("tests/fixtures");
        content.gameCatalogs.pieces = advanced_platformer::loadRoomPieceCatalog(pieces);
        return content;
    }

    inline advanced_platformer::Game fixtureGame(
        advanced_platformer::GameContent content,
        std::uint32_t runSeed = 1,
        int firstLevel = 1)
    {
        return {
            0,
            std::move(content.gameCatalogs),
            std::move(content.npcScripts),
            std::move(content.presentation),
            FixedStepSeconds,
            runSeed,
            firstLevel};
    }

    inline advanced_platformer::Game fixtureGame(const char* pieces = FixturePieces)
    {
        return fixtureGame(fixtureContent(pieces));
    }
}
