#pragma once

#include "common/road_map.hpp"

/* Room for a car close to the player: flat ground without anything on it, and no wall in between. */

struct CarPlace {
    ol::Vec3 position; /* on the ground */
    ol::Vec3 forward;
    bool isByRoad = false; /* nothing is in the way to the road */

    explicit operator bool() const { return forward.x != 0.0F || forward.y != 0.0F; }
};

/* So many metres away, on any side of the player. One by the road comes first. Empty when there is no room. */
CarPlace carPlaceAround(const ol::Player &player, float distance);

/* Whether nothing solid is between two places. */
bool isClearBetween(const ol::Vec3 &from, const ol::Vec3 &to);
