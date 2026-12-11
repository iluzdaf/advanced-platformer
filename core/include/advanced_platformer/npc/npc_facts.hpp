#pragma once

#include <map>
#include <string>

namespace advanced_platformer
{
    class TileMap;
    struct Actor;
    struct NpcBrain;
    struct NpcPerception;

    struct NpcFacts
    {
        bool targetKnown = false;
        bool targetVisible = false;
        bool targetInPrimaryRange = false;
        bool primaryReady = false;
        bool primaryActive = false;
        bool targetInSecondaryRange = false;
        bool secondaryReady = false;
        bool secondaryActive = false;
        bool targetWithinStandoffDistance = false;
        bool heardLanding = false;
        bool heardShot = false;
        bool recentlyHit = false;
        bool targetOnSameSurface = false;
        bool targetWithinNoticeDistance = false;
        bool movementBlocked = false;
        bool hasPatrol = false;
        bool searches = false;
        bool searchTimeUp = false;
        float stateElapsed = 0.0F;
        std::map<std::string, bool> scripted;
    };

    NpcFacts gatherNpcFacts(
        const TileMap& map,
        const Actor& actor,
        const NpcBrain& brain,
        const NpcPerception& perception,
        const Actor* target,
        float stateElapsed);
}
