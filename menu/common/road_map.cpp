#include "common/road_map.hpp"

using namespace ol;

RoadPlace roadAt(const Vec3 &place) {
    /* The game writes these. There is room for more, in case a vector is larger than it looks. */
    static struct {
        Vec3 position;
        Vec3 spare;
        alignas(16) float heading;
        float moreSpare[7];
    } found;
    constexpr int32_t anyRoad = 1;
    constexpr float usual = 3.0F;
    constexpr float farthest = 260.0F; /* metres */
    constexpr float highest = 60.0F;
    if (!menu::natives::roadNode.isKnown()) {
        return {};
    }
    found = {};
    const auto answer =
        menu::natives::roadNode.call<uint32_t>(place, &found.position, &found.heading, anyRoad, usual, false);
    const Vec3 way = found.position - place;
    if ((answer & 1U) == 0 || way.horizontalLength() > farthest || way.z > highest || way.z < -highest) {
        return {};
    }
    const float angle = found.heading * degree;
    return {.position = {.x = found.position.x, .y = found.position.y, .z = found.position.z},
            .forward = {.x = -sin(angle), .y = cos(angle)}};
}

RoadPlace followRoad(const Vec3 &from, const Vec3 &direction, float metres) {
    constexpr float step = 24.0F; /* metres */
    constexpr float shortest = 9.0F;
    constexpr int32_t mostSteps = 16;
    struct Turn {
        float ahead; /* the cosine of the angle */
        float aside; /* and the sine */
        float least; /* that the road there goes the same way, as a cosine */
    };
    /* 0, 25, 55 and 85 degrees, to both sides. The further to the side, the sharper the bend may be. */
    constexpr Turn turns[] = {{1.0F, 0.0F, 0.45F},     {0.906F, 0.423F, 0.3F},   {0.906F, -0.423F, 0.3F},
                              {0.574F, 0.819F, -0.1F}, {0.574F, -0.819F, -0.1F}, {0.087F, 0.996F, -0.1F},
                              {0.087F, -0.996F, -0.1F}};
    Vec3 way = direction.horizontal().normalized();
    RoadPlace here = roadAt(from);
    if (!here || way.lengthSquared() <= 0.0F) {
        return {};
    }
    Vec3 place = from;
    float driven = 0.0F;
    for (int32_t i = 0; i < mostSteps && driven < metres; i++) {
        RoadPlace next;
        Vec3 there;
        for (const Turn &turn : turns) {
            const Vec3 turned = {.x = (way.x * turn.ahead) - (way.y * turn.aside),
                                 .y = (way.x * turn.aside) + (way.y * turn.ahead)};
            const RoadPlace found = roadAt(place + (turned * step));
            there = (found.position - place).horizontal();
            if (found && there.length() > shortest && there.normalized().dot(way) > turn.least) {
                next = found;
                break;
            }
        }
        if (!next) {
            return {};
        }
        way = there.normalized();
        driven += there.length();
        place = next.position;
        here = next;
    }
    const Vec3 along = here.forward.dot(way) < 0.0F ? here.forward * -1.0F : here.forward;
    constexpr float sameWay = 0.6F;
    return {.position = here.position, .forward = along.dot(way) > sameWay ? along : way};
}

namespace {

/* Whether another car stands there. */
bool isTaken(const Vec3 &place) {
    constexpr float reach = 120.0F; /* metres */
    constexpr float carLength = 6.0F;
    static Vec3 wanted;
    static bool isFound;
    wanted = place;
    isFound = false;
    eachNear(EntityKind::Vehicle, reach,
             [](const Entity &entity) { isFound = isFound || entity.position().distance(wanted) < carLength; });
    return isFound;
}

/* Between the middle of the road and its side there may be a wall. */
bool isFree(const Vec3 &road, const Vec3 &side) {
    constexpr Vec3 up = {.z = 1.0F};
    constexpr float halfCar = 1.3F; /* metres */
    const Vec3 way = side - road;
    RayEnd wall;
    return !castRay(road + up, side + (way.normalized() * halfCar) + up, RayKind::World, Player::current(), wall) ||
           !wall.hit;
}

} // namespace

RoadPlace parkingNear(const Vec3 &from) {
    constexpr float aside = 2.4F; /* metres */
    constexpr float farthest = 90.0F;
    constexpr float toPlayer = 4.0F; /* nobody wants a car on their feet */
    constexpr float along[] = {0.0F, 9.0F, -9.0F, 18.0F, -18.0F, 27.0F, -27.0F};
    const RoadPlace nearest = roadAt(from);
    if (!nearest || nearest.position.distance(from) > farthest) {
        return {};
    }
    for (const float metres : along) {
        const RoadPlace road = metres == 0.0F ? nearest : roadAt(nearest.position + (nearest.forward * metres));
        if (!road || road.position.distance(from) > farthest) {
            continue;
        }
        const Vec3 side = road.position + (rightOf(road.forward) * aside);
        const Vec3 place = isFree(road.position, side) ? side : road.position;
        if (place.distance(from) > toPlayer && !isTaken(place)) {
            return {.position = place, .forward = road.forward};
        }
    }
    return {};
}

Vec3 pavementNear(const Vec3 &place) {
    static struct {
        Vec3 position;
        Vec3 spare;
    } found;
    constexpr float farthest = 45.0F; /* metres */
    constexpr float highest = 15.0F;
    if (!menu::natives::safePlace.isKnown()) {
        return place;
    }
    found = {};
    const auto answer = menu::natives::safePlace.call<uint32_t>(place, true, &found.position, 0);
    const Vec3 way = found.position - place;
    if ((answer & 1U) == 0 || way.horizontalLength() > farthest || way.z > highest || way.z < -highest) {
        return place;
    }
    return {.x = found.position.x, .y = found.position.y, .z = found.position.z};
}
