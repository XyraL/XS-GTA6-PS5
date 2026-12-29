#include "common/map_mark.hpp"
#include "world/disasters.hpp"
#include "world/pulled_objects.hpp"

using namespace ol;

namespace tornado {

bool isOn;
int32_t strength;
int32_t many;
bool follows;
bool takesPlayer;
constexpr IntRange strengthRange = {.min = 1, .max = 5, .step = 1, .initial = 3};
constexpr IntRange manyRange = {.min = 1, .max = 3, .step = 1, .initial = 1};

namespace {

constexpr int32_t mostFunnels = 4; /* one of them for send() */

/* How wide, high and fast it is. */
struct Size {
    float reach; /* metres from its middle */
    float core;
    float top;
    float spin; /* metres per second */
    float lift;
    float speed;
};

Size sizeNow() {
    const auto by = static_cast<float>(strength);
    return {
        .reach = 25.0F + (8.0F * by),
        .core = 6.0F + (1.5F * by),
        .top = 35.0F + (12.0F * by),
        .spin = 16.0F + (6.0F * by),
        .lift = 6.0F + (3.0F * by),
        .speed = 5.0F + (1.5F * by),
    };
}

/* --- One of them ------------------------------------------------------------------------------ */

class Funnel {
  public:
    [[nodiscard]] bool isThere() const { return isThere_; }
    [[nodiscard]] const Vec3 &position() const { return base_; }

    /* One that crosses does not turn to the player. */
    void start(bool crosses) {
        constexpr float nearest = 110.0F; /* metres */
        constexpr float farthest = 170.0F;
        constexpr float beside = 25.0F;
        const Vec3 player = Player::current().position();
        base_ = randomAround(player, nearest, farthest);
        base_.z = player.z;
        way_ = (randomAround(player, 0.0F, beside) - base_).horizontal().normalized();
        isThere_ = true;
        crosses_ = crosses;
        followGround(true);
    }

    void end() {
        for (int32_t &number : plumes_) {
            if (number != 0) {
                stopParticle(number);
                number = 0;
            }
        }
        mark_.hide();
        isThere_ = false;
    }

    void update() {
        constexpr float goodbye = 260.0F; /* metres from the player */
        move();
        show();
        mark_.show(base_);
        if (base_.horizontal().distance(Player::current().position().horizontal()) > goodbye) {
            end();
        }
    }

    /* Round and up, and out again at the top. */
    void take(const Entity &entity) const {
        constexpr float grip = 3.0F;     /* how fast something takes the speed of the air, in each second */
        constexpr float below = -20.0F;  /* metres */
        constexpr float tooClose = 0.1F;
        const Size size = sizeNow();
        const Vec3 from = entity.position() - base_;
        const float distance = from.horizontalLength();
        if (distance > size.reach || from.z > size.top || from.z < below) {
            return;
        }
        const Vec3 out = distance > tooClose ? from.horizontal() * (1.0F / distance) : Vec3{.x = 1.0F};
        const Vec3 round = {.x = -out.y, .y = out.x};
        const float closeness = 1.0F - (distance / size.reach);
        const bool isAtTop = from.z > size.top * 0.8F;
        const float inwards = distance > size.core ? 6.0F + (10.0F * closeness) : -4.0F;
        const float up = distance < size.core * 2.0F ? size.lift : size.lift * 0.5F * closeness;
        Vec3 wind = (round * (size.spin * closeness)) - (out * inwards) + Vec3{.z = up};
        if (isAtTop) {
            wind = (out * size.spin) + (round * size.spin) + Vec3{.z = 2.0F};
        }
        const float seconds = frameSeconds();
        const float share = clamp(grip * (0.3F + closeness) * seconds, 0.0F, 1.0F);
        const Vec3 now = entity.velocity();
        const Vec3 againstGravity = {.z = gravity * closeness * seconds};
        entity.setVelocity(now + ((wind - now) * share) + againstGravity);
    }

    [[nodiscard]] bool reaches(const Vec3 &place) const {
        return place.horizontal().distance(base_.horizontal()) < sizeNow().reach;
    }

  private:
    void move() {
        constexpr float wander = 0.6F;
        constexpr float turning = 0.5F; /* how fast it turns to the player */
        const float seconds = frameSeconds();
        Vec3 pull = randomAround({}, 0.0F, wander);
        if (follows && !crosses_) {
            pull += (Player::current().position() - base_).horizontal().normalized() * turning;
        }
        way_ = (way_ + (pull * seconds)).normalized();
        base_ += way_ * (sizeNow().speed * seconds);
        constexpr uint32_t groundFrames = 6;
        if (frameNumber() % groundFrames == 0) {
            followGround(false);
        }
    }

    /* Smoothly, as there are houses in its way. */
    void followGround(bool atOnce) {
        constexpr float above = 60.0F; /* metres */
        constexpr float step = 2.0F;
        float ground = 0.0F;
        if (!surfaceBelow(base_ + Vec3{.z = above}, ground)) {
            return;
        }
        base_.z = atOnce ? ground : base_.z + clamp(ground - base_.z, -step, step);
    }

    void show() {
        constexpr Particle dust = Particle::named("col_bang_generic_dust", "core");
        constexpr Particle sand = Particle::named("col_bang_sand", "core");
        constexpr Particle plume = Particle::named("ent_amb_fire_smoke_plume", "ent_core_amb");
        constexpr uint32_t sandFrames = 4;
        constexpr uint32_t plumeFrames = 12;
        constexpr float turn = 2.4F;   /* radians between two puffs */
        constexpr float climb = 0.137F; /* of the height between two puffs */
        const Size size = sizeNow();
        const uint32_t frame = frameNumber();
        const auto step = static_cast<float>(frame % 1000U);
        if (loadParticles(dust.file)) {
            const float steps = step * climb;
            const float part = steps - static_cast<float>(static_cast<int32_t>(steps)); /* of the height */
            const float radius = size.core * (0.3F + (1.7F * part * part));
            const float angle = step * turn;
            const Vec3 place = {.x = cos(angle) * radius, .y = sin(angle) * radius, .z = size.top * part};
            burstParticleAt(dust, base_ + place, 3.0F + (7.0F * part));
            if (frame % sandFrames == 0) {
                burstParticleAt(sand, randomAround(base_, size.core, size.core * 2.0F), 5.0F);
            }
        }
        if (frame % plumeFrames == 0 && loadParticles(plume.file)) {
            int32_t &number = plumes_[nextPlume_];
            nextPlume_ = (nextPlume_ + 1) % count(plumes_);
            if (number != 0) {
                stopParticle(number);
            }
            number = placeParticle(plume, base_, 3.0F, 0);
        }
    }

    bool isThere_ = false;
    bool crosses_ = false;
    Vec3 base_; /* its middle on the ground */
    Vec3 way_;
    int32_t plumes_[6] = {};
    int32_t nextPlume_ = 0;
    MapMark mark_;
};

Funnel funnels[mostFunnels];
PulledObjects objects;

/* --- All of them ------------------------------------------------------------------------------ */

void take(const Entity &entity) {
    for (const Funnel &funnel : funnels) {
        if (funnel.isThere()) {
            funnel.take(entity);
        }
    }
}

bool isReached(const Vec3 &place) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Funnel &funnel : funnels) {
        if (funnel.isThere() && funnel.reaches(place)) {
            return true;
        }
    }
    return false;
}

void takeVehicle(const Entity &vehicle) {
    if (isReached(vehicle.position())) {
        menu::natives::entityWake.call(vehicle);
        take(vehicle);
    }
}

/* Walking people do not take a speed, so they fall over first. */
void takePerson(const Entity &person) {
    constexpr uint32_t knockFrames = 45;
    if (!isReached(person.position())) {
        return;
    }
    if (frameNumber() % knockFrames == 0) {
        knockOverAt(person.position());
    }
    take(person);
}

void takeAll() {
    constexpr float farthest = 220.0F; /* metres from the player */
    const Player player = Player::current();
    float reach = 0.0F;
    const Funnel *nearest = nullptr;
    for (const Funnel &funnel : funnels) {
        const float distance = funnel.position().distance(player.position()) + sizeNow().reach;
        if (funnel.isThere()) {
            reach = distance > reach ? distance : reach;
            nearest = !nearest || distance < nearest->position().distance(player.position()) + sizeNow().reach
                          ? &funnel
                          : nearest;
        }
    }
    if (!nearest) {
        objects.clear();
        return;
    }
    reach = reach < farthest ? reach : farthest;
    eachNear(EntityKind::Vehicle, reach, takeVehicle);
    eachNear(EntityKind::Person, reach, takePerson);
    objects.update(nearest->position(), sizeNow().reach, take);
    if (takesPlayer && !Player::isTeleporting()) {
        if (const Vehicle own = player.vehicle()) {
            takeVehicle(own);
        } else {
            takePerson(player);
        }
    }
    const float distance = nearest->position().distance(player.position());
    constexpr float felt = 90.0F; /* metres */
    if (distance < felt) {
        groundShake::useNow(1.5F * (1.0F - (distance / felt)));
    }
}

void frame() {
    constexpr int32_t extra = mostFunnels - 1;
    for (int32_t i = 0; i < mostFunnels; i++) {
        Funnel &funnel = funnels[i];
        const bool isWanted = isOn && i < many;
        if (isWanted && !funnel.isThere()) {
            funnel.start(false);
        } else if (!isWanted && i != extra && funnel.isThere()) {
            funnel.end();
        }
        if (funnel.isThere()) {
            funnel.update();
        }
    }
    takeAll();
}

constexpr Setting settings[] = {
    {"tornado_strength", strength, strengthRange},
    {"tornado_many", many, manyRange},
    {"tornado_follows", follows, true},
    {"tornado_takes_player", takesPlayer, true},
};

} // namespace

void send() {
    Funnel &funnel = funnels[mostFunnels - 1];
    if (!funnel.isThere()) {
        funnel.start(true);
    }
}

void endAll() {
    for (Funnel &funnel : funnels) {
        funnel.end();
    }
}

} // namespace tornado

const Feature tornadoFeature = {.settings = tornado::settings, .frame = tornado::frame};
