#include "online/shots.hpp"

#include "common/bullet.hpp"
#include "weapon/carried.hpp"

using namespace ol;

namespace lan {

bool showsTrails;

namespace {

constexpr float speed = 220.0F; /* metres per second; a real bullet would be gone before anybody sees it */
constexpr float trail = 9.0F;   /* metres */

struct Shot {
    Vec3 from;
    Vec3 way;            /* one metre of it */
    float length = 0.0F; /* metres. 0 for none */
    float head = 0.0F;   /* how far it is */
    float age = 0.0F;    /* seconds */
    bool isHidden = false;
};

Shot shots[16];
int32_t nextShot;

/* From the hand, and a bit ahead, where the gun ends. */
Vec3 muzzleOf(const Person &shooter, const Vec3 &at) {
    constexpr float gunLength = 0.55F; /* metres */
    constexpr float beside = 0.9F;     /* out of a window */
    constexpr Vec3 shoulder = {.z = 0.5F};
    Vec3 hand;
    if (!areKnown(needs<skeletonNeeds>) || !findBone(shooter, textKeyOf("SKEL_R_Hand"), hand)) {
        hand = shooter.position() + shoulder;
    }
    return hand + ((at - hand).normalized() * (shooter.vehicle() ? beside : gunLength));
}

void fire(const Person &shooter, Weapon weapon, const Vec3 &from, const Vec3 &at) {
    constexpr int32_t noDamage = 0;
    constexpr float ownSpeed = -1.0F; /* the weapon's */
    if (!canFire(weapon)) {
        return;
    }
    if (menu::natives::bulletPast.isKnown()) {
        menu::natives::bulletPast.call(from, at, noDamage, true, weapon, shooter, true, ownSpeed, true, shooter,
                                       shooter.vehicle());
    } else if (menu::natives::bullet.isKnown()) {
        menu::natives::bullet.call(from, at, noDamage, true, weapon, shooter, true, ownSpeed, true);
    }
}

/* Whether a wall is in front of it. */
bool isBehindSomething(const Vec3 &place, const Player &player) {
    constexpr float closeEnough = 0.7F; /* metres */
    RayEnd end;
    const Vec3 eye = cameraPosition();
    return areKnown(needs<cameraRayNeeds>) && castRay(eye, place, RayKind::World, player, end) && end.hit &&
           end.position.distance(place) > closeEnough;
}

void drawTrail(const Shot &shot) {
    constexpr uint32_t warm = 0xffd99a;
    constexpr float thickest = 4.0F;
    constexpr float thinnest = 1.5F;
    constexpr float thinAt = 60.0F; /* metres */
    const float tail = clamp(shot.head - trail, 0.0F, shot.length);
    const Vec3 front = shot.from + (shot.way * clamp(shot.head, 0.0F, shot.length));
    const Vec3 back = shot.from + (shot.way * tail);
    ScreenPoint from;
    ScreenPoint to;
    if (findPoint(front, to) && findPoint(back, from)) {
        const float away = front.distance(cameraPosition());
        drawLine(from, to, warm, thickest - ((thickest - thinnest) * clamp(away / thinAt, 0.0F, 1.0F)));
    }
}

void flash(const Shot &shot) {
    constexpr float range = 5.0F; /* metres */
    constexpr float strength = 12.0F;
    constexpr int32_t red = 255;
    constexpr int32_t green = 190;
    constexpr int32_t blue = 110;
    menu::natives::light.call(shot.from, red, green, blue, range, strength);
}

} // namespace

void showShot(const Person &shooter, Weapon weapon, const Vec3 &at) {
    if (!isGun(weapon)) {
        return;
    }
    const Vec3 from = muzzleOf(shooter, at);
    const Vec3 way = at - from;
    fire(shooter, weapon, from, at);
    shots[nextShot] = {.from = from, .way = way.normalized(), .length = way.length()};
    nextShot = (nextShot + 1) % count(shots);
}

void updateShots(const Player &player) {
    constexpr uint32_t betweenLooks = 3; /* frames, as each look costs a bit */
    constexpr float flashSeconds = 0.05F;
    const bool canDraw = showsTrails && areKnown(needs<trailNeeds>);
    for (int32_t i = 0; i < count(shots); i++) {
        Shot &shot = shots[i];
        if (shot.length <= 0.0F) {
            continue;
        }
        const bool isFirst = shot.age <= 0.0F;
        if (shot.age < flashSeconds && menu::natives::light.isKnown()) {
            flash(shot);
        }
        shot.age += frameSeconds();
        shot.head += speed * frameSeconds();
        if (canDraw) {
            if (isFirst || (tickNumber() + static_cast<uint32_t>(i)) % betweenLooks == 0) {
                const float middle = clamp(shot.head - (trail * 0.5F), 0.0F, shot.length);
                shot.isHidden = isBehindSomething(shot.from + (shot.way * middle), player);
            }
            if (!shot.isHidden) {
                drawTrail(shot);
            }
        }
        if (shot.head - trail >= shot.length) {
            shot.length = 0.0F;
        }
    }
}

void forgetShots() {
    for (Shot &shot : shots) {
        shot = {};
    }
}

} // namespace lan
