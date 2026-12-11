#pragma once

#include <glm/vec2.hpp>

#include "advanced_platformer/math/coordinates.hpp"

namespace advanced_platformer
{
    struct Aabb
    {
        glm::vec2 topLeft = {0.0F, 0.0F};
        glm::vec2 size = {0.0F, 0.0F};
    };

    float rightOf(const Aabb& box);
    float bottomOf(const Aabb& box);

    glm::vec2 centerOf(const Aabb& box);
    glm::vec2 topCenterOf(const Aabb& box);
    glm::vec2 feetOf(const Aabb& box);

    Aabb boxCenteredOn(glm::vec2 center, glm::vec2 size);
    Aabb boxStandingOn(glm::vec2 feet, glm::vec2 size);
    void moveFeetTo(Aabb& box, glm::vec2 feet);
    Aabb boxInCell(int tileSize, Cell cell, glm::vec2 size);

    CellRange cellsCovered(int tileSize, const Aabb& box);
    bool overlaps(const Aabb& first, const Aabb& second);
    Aabb unionOf(const Aabb& first, const Aabb& second);
    bool contains(const Aabb& box, glm::vec2 point);
}
