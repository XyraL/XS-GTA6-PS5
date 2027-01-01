#pragma once

#include "common/roads.hpp"

/* Where the game has its roads and pavements, also where nobody drives or walks right now. */

/* To the right of a direction without a height. */
constexpr ol::Vec3 rightOf(const ol::Vec3 &forward) {
    return {.x = forward.y, .y = -forward.x};
}

/* The nearest one to a place, or an empty one. */
RoadPlace roadAt(const ol::Vec3 &place);

/* So many metres along the road and around its bends. Empty when it ends before. */
RoadPlace followRoad(const ol::Vec3 &from, const ol::Vec3 &direction, float metres);

/* At the side of a road near a place, where no other car stands and no wall is in the way. */
RoadPlace parkingNear(const ol::Vec3 &from);

/* Where people walk, near a place. The place itself when there is nothing. */
ol::Vec3 pavementNear(const ol::Vec3 &place);

inline constexpr auto roadMapNeeds = ol::listOf<menu::natives::roadNode, ol::rayNeeds, ol::nearbyNeeds>;
