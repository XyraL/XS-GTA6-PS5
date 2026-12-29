#include "world/disasters.hpp"
#include "world/pulled_objects.hpp"

using namespace ol;

/* --- The shaking of the camera ----------------------------------------------------------------- */

namespace {

float shakeNow;
float shownShake;

/* The game's shake for a camera in somebody's hand, but much stronger. */
void updateShake() {
    constexpr uint32_t handShake = 0xec6aa82d;
    constexpr float step = 0.25F; /* starting it again too often looks jumpy */
    constexpr uint32_t framesBetween = 6;
    const float wanted = shakeNow;
    shakeNow = 0.0F;
    if (!areKnown(needs<menu::natives::cameraShake, menu::natives::cameraStopShake>)) {
        return;
    }
    if (wanted <= 0.0F) {
        if (shownShake > 0.0F) {
            menu::natives::cameraStopShake.call(1);
            shownShake = 0.0F;
        }
    } else if (frameNumber() % framesBetween == 0 && __builtin_fabsf(wanted - shownShake) > step) {
        menu::natives::cameraShake.call(handShake, wanted);
        shownShake = wanted;
    }
}

} // namespace

/* When there is more than one, the strongest counts. */
void groundShake::useNow(float amount) {
    shakeNow = amount > shakeNow ? amount : shakeNow;
}

/* --- The earthquake ---------------------------------------------------------------------------- */

namespace earthquake {

int32_t size;
bool keepsComing;
bool cutsPower;
bool startsFires;
constexpr IntRange sizeRange = {.min = 4, .max = 9, .step = 1, .initial = 7};

namespace {

constexpr float reach = 90.0F; /* metres around the player */

float powerNow; /* 0 to 1, for the functions that get only an entity */
PulledObjects objects;

void jolt(const Entity &entity) {
    constexpr float highest = 2.0F; /* metres; what is in the air feels nothing */
    if (entity.height() > highest) {
        return;
    }
    const float side = 2.2F * powerNow;
    const Vec3 kick = {
        .x = randomBetween(-side, side),
        .y = randomBetween(-side, side),
        .z = randomBetween(0.0F, 3.2F * powerNow),
    };
    entity.setVelocity(entity.velocity() + kick);
}

void joltVehicle(const Entity &vehicle) {
    menu::natives::entityWake.call(vehicle);
    jolt(vehicle);
}

/* Some fall, and the others hold on or run. */
void frighten(const Entity &entity) {
    constexpr int32_t milliseconds = 6000;
    const Person person = entity.asPerson();
    if (!person.isAlive() || !person.isOut() || !person.isStreetLife()) {
        return;
    }
    const int32_t luck = randomBelow(100);
    if (static_cast<float>(luck) < 45.0F * powerNow) {
        knockOverAt(person.position());
    } else if (!person.isAnimal() && luck > 70) {
        menu::natives::pedCower.call(person, milliseconds, Player::current(), 0);
    }
}

class Quake {
  public:
    void start(float power, int32_t aftershocks) {
        constexpr float shortest = 6.0F; /* seconds */
        power_ = power;
        length_ = shortest + (14.0F * power);
        age_ = 0.0F;
        aftershocks_ = aftershocks;
        isShaking_ = true;
    }

    void stop() { *this = {}; }

    void update() {
        const float seconds = frameSeconds();
        if (darkness_ > 0.0F) {
            darkness_ -= seconds;
            powerCut::useNow();
        }
        if (isShaking_) {
            shake(seconds);
        } else {
            waitForNext(seconds);
        }
    }

  private:
    void shake(float seconds) {
        constexpr float swell = 1.5F; /* seconds */
        constexpr float fade = 3.0F;
        constexpr float enoughForPower = 0.4F;
        constexpr float dark = 45.0F; /* seconds */
        age_ += seconds;
        if (age_ >= length_) {
            isShaking_ = false;
            powerNow = 0.0F;
            objects.clear();
            wait_ = randomBetween(12.0F, 28.0F);
            return;
        }
        powerNow = power_ * clamp(age_ / swell, 0.0F, 1.0F) * clamp((length_ - age_) / fade, 0.0F, 1.0F);
        groundShake::useNow(5.0F * powerNow);
        if (cutsPower && power_ >= enoughForPower && age_ > swell) {
            darkness_ = dark * power_;
        }
        move();
        if (startsFires) {
            burn();
        }
    }

    static void move() {
        constexpr uint32_t vehicleFrames = 5;
        constexpr uint32_t personFrames = 25;
        constexpr float objectReach = 30.0F;
        const uint32_t frame = frameNumber();
        if (frame % vehicleFrames == 0) {
            eachNear(EntityKind::Vehicle, reach, joltVehicle);
            if (const Vehicle own = Player::current().vehicle()) {
                jolt(own);
            }
        }
        if (frame % personFrames == 0) {
            eachNear(EntityKind::Person, reach, frighten);
        }
        objects.update(Player::current().position(), objectReach, [](const Entity &object) {
            constexpr int32_t oneIn = 6;
            if (randomBelow(oneIn) == 0) {
                jolt(object);
            }
        });
    }

    /* Broken pipes, not too close to the player. */
    void burn() const {
        constexpr uint32_t framesBetween = 30;
        constexpr float enough = 0.5F;
        constexpr float nearest = 22.0F; /* metres */
        constexpr float farthest = 70.0F;
        if (power_ < enough || frameNumber() % framesBetween != 0 || randomBelow(100) >= 25) {
            return;
        }
        const Vec3 place = randomAround(Player::current().position(), nearest, farthest);
        float ground = 0.0F;
        if (surfaceBelow(place + Vec3{.z = 20.0F}, ground)) {
            const Vec3 leak = {.x = place.x, .y = place.y, .z = ground + 0.5F};
            explodeByNobodyAt(leak, randomBelow(2) == 0 ? ExplosionKind::Molotov : ExplosionKind::Grenade, 1.0F);
        }
    }

    void waitForNext(float seconds) {
        constexpr float weaker = 0.55F;
        constexpr float quiet = 60.0F; /* seconds until a new one when they keep coming */
        if (aftershocks_ > 0) {
            wait_ -= seconds;
            if (wait_ <= 0.0F) {
                start(power_ * weaker, aftershocks_ - 1);
            }
        } else if (keepsComing) {
            calm_ += seconds;
            if (calm_ >= quiet) {
                calm_ = 0.0F;
                earthquake::start();
            }
        }
    }

    bool isShaking_ = false;
    float power_ = 0.0F; /* 0 to 1 */
    float length_ = 0.0F;
    float age_ = 0.0F;
    float wait_ = 0.0F;
    float calm_ = 0.0F;
    float darkness_ = 0.0F; /* seconds that are left */
    int32_t aftershocks_ = 0;
};

Quake quake;

void frame() {
    quake.update();
    updateShake();
}

constexpr Setting settings[] = {
    {"quake_size", size, sizeRange},
    {"quakes_keep_coming", keepsComing, false},
    {"quake_cuts_power", cutsPower, true},
    {"quake_starts_fires", startsFires, true},
};

} // namespace

void start() {
    constexpr int32_t aftershocks = 2;
    constexpr int32_t steps = sizeRange.max - sizeRange.min + 1;
    const float power = static_cast<float>(size - sizeRange.min + 1) / static_cast<float>(steps);
    quake.start(power, aftershocks);
}

void stop() {
    quake.stop();
    objects.clear();
}

} // namespace earthquake

const Feature earthquakeFeature = {.settings = earthquake::settings, .frame = earthquake::frame};
