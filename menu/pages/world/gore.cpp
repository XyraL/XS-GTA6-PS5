#include "world/gore.hpp"

#include "common/fixed_list.hpp"
#include "common/skeleton.hpp"
#include "particles/particles.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace gore {

bool isOn;
int32_t throwSpeed;
constexpr IntRange throwRange = {.min = 0, .max = 30, .step = 2, .initial = 8};

namespace {

constexpr Particle burst = Particle::named("blood_explosion", "core");

constexpr uint32_t head = textKeyOf("SKEL_Head");
constexpr uint32_t bones[] = {
    head,
    textKeyOf("SKEL_Neck_1"),
    textKeyOf("SKEL_Pelvis"),
    textKeyOf("SKEL_L_UpperArm"),
    textKeyOf("SKEL_L_Forearm"),
    textKeyOf("SKEL_R_UpperArm"),
    textKeyOf("SKEL_R_Forearm"),
    textKeyOf("SKEL_L_Thigh"),
    textKeyOf("SKEL_L_Calf"),
    textKeyOf("SKEL_R_Thigh"),
    textKeyOf("SKEL_R_Calf"),
};

/* Goes on bleeding for a while. */
struct Wound {
    Person person;
    uint32_t bone = 0;
    uint32_t since = 0;
    bool isDeadly = false;
};

FixedList<Wound, 16> wounds;

/* Where the player shot last. */
struct Shot {
    Vec3 place;
    uint32_t frame = 0;
    bool isKnown = false;
};

Shot shot;

void watchShots() {
    constexpr float reach = 250.0F; /* metres */
    RayEnd end;
    if (isPlayerShooting() && cameraRay(reach, end) && end.hit) {
        shot = {.place = end.position, .frame = frameNumber(), .isKnown = true};
    }
}

/* The part of the body that is closest to where the player shot, or the middle for anything else. */
uint32_t boneHit(const Person &person) {
    constexpr uint32_t recent = 8; /* frames */
    constexpr float farthest = 1.0F;
    if (!shot.isKnown || frameNumber() - shot.frame > recent) {
        return 0;
    }
    uint32_t best = 0;
    float bestDistance = farthest;
    for (const uint32_t bone : bones) {
        Vec3 place;
        if (findBone(person, bone, place) && place.distance(shot.place) < bestDistance) {
            best = bone;
            bestDistance = place.distance(shot.place);
        }
    }
    return best;
}

bool areLoaded() {
    const bool isBurstLoaded = loadParticles(burst.file);
    return loadParticles(bloodMist.file) && isBurstLoaded;
}

void throwBody(const Person &person) {
    constexpr Vec3 up = {.z = 0.45F};
    const Vec3 away = (person.position() - Player::current().position()).horizontal().normalized();
    if (throwSpeed > 0) {
        person.push(away + up, static_cast<float>(throwSpeed));
    }
}

/* Returns false when it has stopped. */
bool bleed(const Wound &wound) {
    constexpr uint32_t shortTime = 20; /* frames */
    constexpr uint32_t longTime = 100;
    constexpr uint32_t framesBetween = 5;
    const uint32_t age = frameNumber() - wound.since;
    if (!wound.person || age > (wound.isDeadly ? longTime : shortTime)) {
        return false;
    }
    if (age % framesBetween == 0) {
        const float left = 1.0F - (static_cast<float>(age) / static_cast<float>(longTime));
        burstParticle(bloodMist, wound.person, wound.bone, 1.0F + (2.0F * left));
    }
    return true;
}

void frame() {
    if (!isOn) {
        wounds.clear();
        shot = {};
        return;
    }
    watchShots();
    if (!areLoaded()) {
        return;
    }
    for (int32_t i = wounds.size() - 1; i >= 0; i--) {
        if (!bleed(wounds[i])) {
            wounds.remove(i);
        }
    }
}

constexpr Setting settings[] = {
    {"more_gore", isOn, false},
    {"gore_throw", throwSpeed, throwRange},
};

} // namespace

void hurt(const Person &person, int32_t lost, bool isDead) {
    constexpr int32_t bigHit = 40; /* points */
    if (!isOn || !areLoaded()) {
        return;
    }
    const uint32_t bone = boneHit(person);
    const bool isHead = bone == head;
    if (isDead || isHead || lost >= bigHit) {
        constexpr float big = 1.6F;
        constexpr float normal = 0.8F;
        burstParticle(burst, person, bone, isDead && isHead ? big : normal);
    }
    if (wounds.isFull()) {
        wounds.remove(0);
    }
    wounds.add({.person = person, .bone = bone, .since = frameNumber(), .isDeadly = isDead});
    if (isDead) {
        throwBody(person);
    }
}

} // namespace gore

const Feature goreFeature = {.settings = gore::settings, .frame = gore::frame};
