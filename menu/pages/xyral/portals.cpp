#include "common/map_mark.hpp"
#include "common/screen_box.hpp"
#include "weapon/weapon.hpp"
#include "xyral/powers.hpp"

using namespace ol;

namespace portals {

bool isGunOn;
bool carsToo;
int32_t colors;
const char *const colorNames[] = {"Blue & orange", "Gold & ice", "Green & purple", "Red & white", nullptr};

namespace {

constexpr uint32_t colorPairs[][2] = {
    {0x2E8BFF, 0xFF8A1E}, {0xFFC83C, 0xBFE9FF}, {0x3CFF6B, 0xB04BFF}, {0xFF3B3B, 0xFFFFFF}};
static_assert(count(colorNames) == count(colorPairs) + 1, "one name for each");

/* An upright ring that stands on the ground. */
struct Portal {
    static constexpr float width = 2.4F; /* metres from the middle, so that a car fits */
    static constexpr float height = 2.0F;

    Vec3 middle;
    Vec3 forward; /* out of it */
    bool isThere = false;
    MapMark mark;
};

Portal both[2];
int32_t next;
uint32_t closedUntil; /* frame; or else who comes out would go in again */

/* --- Putting them ------------------------------------------------------------------------------ */

void put(const Vec3 &ground, const Vec3 &forward) {
    Portal &portal = both[next];
    portal.middle = ground + Vec3{.z = Portal::height};
    portal.forward = forward.horizontal().normalized();
    portal.isThere = true;
    showHelp(next == 0 ? "The first portal is there. Put the second one somewhere else."
                       : "Both portals are there. Walk or drive through one.");
    next = 1 - next;
    constexpr uint32_t wait = 45; /* frames */
    closedUntil = frameNumber() + wait;
}

/* On the ground there, or in front of the wall that was hit. */
void putAt(const Vec3 &hit) {
    constexpr float beforeWall = 1.0F; /* metres */
    constexpr Vec3 up = {.z = 1.5F};
    const Vec3 toPlayer = (Player::current().position() - hit).horizontal().normalized();
    Vec3 place = hit + (toPlayer * beforeWall);
    float ground = 0.0F;
    if (surfaceBelow(place + up, ground)) {
        place.z = ground;
    }
    put(place, toPlayer);
}

/* --- Going through ----------------------------------------------------------------------------- */

/* The same direction, seen from the other portal: what goes into one comes out of the other. */
Vec3 turnedThrough(const Vec3 &way, const Portal &from, const Portal &to) {
    const float turn =
        headingOf(to.forward.x, to.forward.y) - headingOf(-from.forward.x, -from.forward.y);
    const float c = cos(turn);
    const float s = sin(turn);
    return {.x = (way.x * c) - (way.y * s), .y = (way.x * s) + (way.y * c), .z = way.z};
}

bool isIn(const Vec3 &place, const Portal &portal, float depth) {
    const Vec3 from = place - portal.middle;
    const float through = from.dot(portal.forward);
    const Vec3 side = {.x = portal.forward.y, .y = -portal.forward.x};
    const float across = from.dot(side);
    return through < depth && through > -depth && across < Portal::width && across > -Portal::width &&
           from.z < Portal::height * 1.3F && from.z > -Portal::height * 1.3F;
}

void leave(const Entity &body, const Portal &from, const Portal &to) {
    constexpr float outside = 3.2F; /* metres */
    constexpr float loaded = 180.0F;
    constexpr uint32_t wait = 40; /* frames */
    constexpr float slowest = 2.0F; /* so that it does not stay in the ring */
    const float above = body.position().z - from.middle.z;
    const Vec3 place = to.middle + (to.forward * outside) + Vec3{.z = above + 0.2F};
    Vec3 velocity = turnedThrough(body.velocity(), from, to);
    if (velocity.length() < slowest) {
        velocity = to.forward * slowest;
    }
    const bool isPlayer = body == Player::current() || body == Player::current().vehicle();
    closedUntil = isPlayer ? frameNumber() + wait : closedUntil;
    if (isPlayer && from.middle.distance(to.middle) > loaded) {
        Player::teleport(place); /* which loads the world there first */
        return;
    }
    body.setPosition(place);
    menu::natives::entitySetHeading.call(body, headingOf(to.forward.x, to.forward.y) / degree);
    body.setVelocity(velocity);
}

void goThrough(const Entity &body, float depth) {
    for (int32_t i = 0; i < 2; i++) {
        if (isIn(body.position(), both[i], depth)) {
            leave(body, both[i], both[1 - i]);
            return;
        }
    }
}

void useThem() {
    constexpr float walking = 0.9F; /* metres */
    constexpr float driving = 2.6F;
    constexpr float reach = 120.0F;
    constexpr uint32_t trafficFrames = 2;
    const Player player = Player::current();
    if (!both[0].isThere || !both[1].isThere || !player || Player::isTeleporting()) {
        return;
    }
    if (frameNumber() >= closedUntil) {
        const Vehicle vehicle = player.vehicle();
        goThrough(vehicle ? Entity(vehicle) : Entity(player), vehicle ? driving : walking);
    }
    if (carsToo && frameNumber() % trafficFrames == 0) {
        eachNear(EntityKind::Vehicle, reach, [](const Entity &vehicle) { goThrough(vehicle, driving); });
    }
}

/* --- How they look ----------------------------------------------------------------------------- */

void drawRing(const Portal &portal, float size, uint32_t color, float line) {
    constexpr int32_t corners = 18;
    const Vec3 side = {.x = portal.forward.y, .y = -portal.forward.x};
    ScreenPoint last;
    bool hasLast = false;
    for (int32_t i = 0; i <= corners; i++) {
        const float angle = fullTurn * static_cast<float>(i) / static_cast<float>(corners);
        const Vec3 place = portal.middle + (side * (cos(angle) * Portal::width * size)) +
                           Vec3{.z = sin(angle) * Portal::height * size};
        ScreenPoint point;
        const bool isSeen = findPoint(place, point);
        if (isSeen && hasLast) {
            drawLine(last, point, color, line);
        }
        last = point;
        hasLast = isSeen;
    }
}

void show(Portal &portal, uint32_t color) {
    constexpr float seenFrom = 140.0F; /* metres */
    portal.mark.show(portal.middle);
    const float distance = portal.middle.distance(Player::current().position());
    if (distance > seenFrom) {
        return;
    }
    const auto red = static_cast<int32_t>((color >> 16U) & 0xffU);
    const auto green = static_cast<int32_t>((color >> 8U) & 0xffU);
    const auto blue = static_cast<int32_t>(color & 0xffU);
    if (menu::natives::light.isKnown()) {
        constexpr float range = 9.0F; /* metres */
        constexpr float strength = 30.0F;
        menu::natives::light.call(portal.middle, red, green, blue, range, strength);
    }
    if (areKnown(needs<screenBoxNeeds>)) {
        constexpr float pulse = 0.08F;
        constexpr uint32_t white = 0xFFFFFF;
        const float time = static_cast<float>(frameNumber() % 3600U) * 0.16F;
        const float size = 1.0F + (pulse * sin(withinTurn(time)));
        const float line = clamp(160.0F / (distance + 1.0F), 3.0F, 26.0F);
        drawRing(portal, size, color, line);
        drawRing(portal, size * 0.94F, white, line * 0.35F);
        drawRing(portal, 0.35F + (0.5F * (1.0F + sin(withinTurn(time * 0.5F))) * 0.5F), color, line * 0.5F);
    }
}

void frame() {
    constexpr float reach = 250.0F; /* metres */
    RayEnd end;
    if (isGunOn && !isMenuOpen() && isPlayerShooting() && frameNumber() >= closedUntil && cameraRay(reach, end) &&
        end.hit) {
        putAt(end.position);
    }
    for (int32_t i = 0; i < 2; i++) {
        if (both[i].isThere) {
            show(both[i], colorPairs[colors][i]);
        }
    }
    useThem();
}

constexpr Setting settings[] = {
    {"portal_colors", colors, colorNames, 0},
    {"portal_traffic", carsToo, false},
};

} // namespace

void putWhereLooked() {
    constexpr float reach = 100.0F; /* metres */
    RayEnd end;
    if (cameraRay(reach, end) && end.hit) {
        putAt(end.position);
    } else {
        showHelp("Look at something closer.");
    }
}

void putHere() {
    constexpr float ahead = 4.0F; /* metres */
    const Player player = Player::current();
    const Vec3 place = player.position() + (player.forward().horizontal().normalized() * ahead);
    putAt(place);
}

void removeBoth() {
    for (Portal &portal : both) {
        portal.isThere = false;
        portal.mark.hide();
    }
    next = 0;
}

} // namespace portals

const Feature portalsFeature = {
    .settings = portals::settings,
    .init =
        [] {
            for (portals::Portal &portal : portals::both) {
                portal.isThere = false;
            }
            portals::next = 0;
        },
    .frame = portals::frame,
};
