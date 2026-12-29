#include "common/roads.hpp"

#include "originals/originals.hpp"

using namespace ol;

RoadPlace findRoad(const Vec3 &from, float nearest, float farthest, const Vec3 &ahead) {
    static struct {
        Vec3 from;
        Vec3 ahead;
        float nearest;
        float farthest;
        int32_t seen;
        RoadPlace place;
    } search;
    constexpr float driving = 2.5F; /* metres per second */
    constexpr float behind = 11.0F; /* metres, so that both have room */
    search = {.from = from, .ahead = ahead.horizontal().normalized(), .nearest = nearest, .farthest = farthest};
    eachNear(EntityKind::Vehicle, farthest + from.distance(Player::current().position()), [](const Entity &entity) {
        constexpr float narrow = 0.8F; /* the cosine of the angle */
        const Vec3 way = entity.position() - search.from;
        const float distance = way.length();
        const bool isAhead = search.ahead.lengthSquared() == 0.0F ||
                             way.horizontal().normalized().dot(search.ahead) > narrow;
        if (distance < search.nearest || distance > search.farthest || !isAhead || !entity.isStreetLife() ||
            entity.speed() < driving || !originals::isRoadVehicle(entity.asVehicle())) {
            return;
        }
        /* Any of them, with the same chance for each. */
        search.seen++;
        if (randomBelow(search.seen) == 0) {
            const Vec3 forward = entity.forward().horizontal().normalized();
            search.place = {.position = entity.position() - (forward * behind), .forward = forward};
        }
    });
    return search.place;
}
