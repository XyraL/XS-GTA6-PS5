#pragma once

#include "ol/ol.hpp"

/* The game does not tell the menu where its roads are, but somebody who drives is on one. */

struct RoadPlace {
    ol::Vec3 position;
    ol::Vec3 forward; /* the way they drive there */

    explicit operator bool() const { return forward.x != 0.0F || forward.y != 0.0F; }
};

/* On a road around a place, at least and at most this many metres away. With a direction it is somewhere ahead. Empty
 * when nobody drives there. */
RoadPlace findRoad(const ol::Vec3 &from, float nearest, float farthest, const ol::Vec3 &ahead = {});

inline constexpr auto roadNeeds = ol::listOf<ol::nearbyNeeds, ol::natives::entityVelocity>;
