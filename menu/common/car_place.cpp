#include "common/car_place.hpp"

using namespace ol;

namespace {

constexpr float halfWidth = 1.35F; /* metres, with a little room to walk around it */
constexpr float halfLength = 2.95F;
constexpr Vec3 toTheHood = {.z = 0.75F};
constexpr Vec3 toTheEyes = {.z = 0.6F}; /* from the middle of a person */

/* The ground there, when it is about as high as where the player stands. */
bool groundAt(const Vec3 &place, float &height) {
    constexpr float above = 1.6F; /* metres */
    constexpr float below = 2.6F;
    RayEnd end;
    if (!castRay(place + Vec3{.z = above}, place - Vec3{.z = below}, RayKind::World, Player::current(), end) ||
        !end.hit) {
        return false;
    }
    height = end.position.z;
    return true;
}

/* Stands a car there in mind: all of its corners need the same ground, and nothing may be inside of it. */
bool fits(const Vec3 &place, const Vec3 &forward, Vec3 &out) {
    constexpr float mostSlope = 0.5F; /* metres between its middle and a corner */
    constexpr Vec3 overTheRoof = {.z = 2.3F};
    constexpr int32_t corners = 4;
    constexpr float across[corners] = {-1.0F, 1.0F, 1.0F, -1.0F};
    constexpr float along[corners] = {1.0F, 1.0F, -1.0F, -1.0F};
    float ground = 0.0F;
    if (!groundAt(place, ground)) {
        return false;
    }
    Vec3 corner[corners];
    const Vec3 right = rightOf(forward);
    for (int32_t i = 0; i < corners; i++) {
        corner[i] = place + (right * (across[i] * halfWidth)) + (forward * (along[i] * halfLength));
        float height = 0.0F;
        if (!groundAt(corner[i], height) || height - ground > mostSlope || ground - height > mostSlope) {
            return false;
        }
        corner[i].z = height;
        corner[i] += toTheHood;
    }
    for (int32_t i = 0; i < corners; i++) {
        if (!isClearBetween(corner[i], corner[(i + 1) % corners])) {
            return false;
        }
    }
    out = {.x = place.x, .y = place.y, .z = ground};
    return isClearBetween(corner[0], corner[2]) && isClearBetween(corner[1], corner[3]) &&
           isClearBetween(out + toTheHood, out + overTheRoof);
}

/* Or else it may be the hall of a building. */
bool isUnderTheSky(const Vec3 &place) {
    constexpr Vec3 up = {.z = 40.0F};
    return isClearBetween(place + toTheHood, place + up);
}

} // namespace

bool isClearBetween(const Vec3 &from, const Vec3 &to) {
    RayEnd wall;
    return !castRay(from, to, RayKind::Solid, Player::current(), wall) || !wall.hit;
}

CarPlace carPlaceAround(const Player &player, float distance) {
    constexpr int32_t sides = 12;
    constexpr float farthestRoad = 45.0F; /* metres */
    const Vec3 from = player.position();
    RoadPlace road = roadAt(from);
    if (road && road.position.distance(from) > farthestRoad) {
        road = {};
    }
    const Vec3 toRoad = (road.position - from).horizontal();
    constexpr float onTheRoad = 1.0F;
    const Vec3 first =
        road && toRoad.length() > onTheRoad ? toRoad.normalized() : player.forward().horizontal().normalized();
    CarPlace otherwise;
    for (int32_t i = 0; i < sides; i++) {
        /* First where the road is, and then more and more to both sides of it. */
        const auto steps = static_cast<float>(i % 2 == 0 ? i / 2 : -(i + 1) / 2);
        const float angle = steps * (fullTurn / static_cast<float>(sides));
        const Vec3 way = {.x = (first.x * cos(angle)) - (first.y * sin(angle)),
                          .y = (first.x * sin(angle)) + (first.y * cos(angle))};
        const Vec3 place = from + (way * distance);
        if (!isClearBetween(from + toTheEyes, place + toTheEyes)) {
            continue;
        }
        /* Along the road, or else with its side to the player. */
        const Vec3 ways[] = {road ? road.forward : rightOf(way), rightOf(way)};
        for (int32_t turn = road ? 0 : 1; turn < count(ways); turn++) {
            CarPlace found = {.forward = ways[turn]};
            if (!fits(place, ways[turn], found.position)) {
                continue;
            }
            found.isByRoad = road && isClearBetween(found.position + toTheHood, road.position + toTheHood);
            if (found.isByRoad) {
                return found;
            }
            if (!otherwise && isUnderTheSky(found.position)) {
                otherwise = found;
            }
            break;
        }
    }
    return otherwise;
}
