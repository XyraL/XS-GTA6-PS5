#include "world/disasters.hpp"
#include "world/pulled_objects.hpp"

using namespace ol;

namespace {

/* Moves a number towards another one, by at most this much. */
float towards(float now, float wanted, float step) {
    return now + clamp(wanted - now, -step, step);
}

PulledObjects blown;

} // namespace

/* --- Hurricane --------------------------------------------------------------------------------- */

namespace hurricane {

bool isOn;
int32_t flood;
bool hasTornadoes;
constexpr IntRange floodRange = {.min = 0, .max = 12, .step = 1, .initial = 4};

namespace {

float level;      /* metres that the water has risen */
float strength;   /* 0 to 1, grows when it comes and shrinks when it goes */
float heading;    /* of the wind */
Vec3 gustNow;     /* metres per second that it adds now */
float flashIn;    /* seconds */
float tornadoIn;  /* seconds */
float darkFor;    /* seconds */

void blow(const Entity &entity) {
    entity.setVelocity(entity.velocity() + gustNow);
}

void blowVehicle(const Entity &vehicle) {
    constexpr float strongGust = 0.5F;
    if (gustNow.length() > strongGust) {
        menu::natives::entityWake.call(vehicle); /* parked cars only move in the strongest ones */
    }
    blow(vehicle);
}

void blowPerson(const Entity &person) {
    constexpr int32_t oneIn = 40;
    if (person.asPerson().isOut() && randomBelow(oneIn) == 0) {
        knockOverAt(person.position());
    }
}

/* Comes and goes, and turns slowly. */
void updateGusts() {
    constexpr uint32_t framesBetween = 6;
    constexpr float reach = 80.0F;       /* metres */
    constexpr float objectReach = 35.0F;
    constexpr float turning = 0.05F;
    const auto time = static_cast<float>(frameNumber() % 100'000U);
    heading = withinTurn(heading + (turning * frameSeconds()));
    const float wave = 0.5F + (0.5F * sin(withinTurn(time * 0.021F)) * sin(withinTurn(time * 0.0047F)));
    const Vec3 way = {.x = -sin(heading), .y = cos(heading)};
    gustNow = way * (0.8F * wave * strength);
    if (frameNumber() % framesBetween == 0) {
        eachNear(EntityKind::Vehicle, reach, blowVehicle);
        eachNear(EntityKind::Person, reach, blowPerson);
        if (const Vehicle own = Player::current().vehicle()) {
            blow(own);
        }
    }
    blown.update(Player::current().position(), objectReach, blow);
}

void updateLightning(float seconds) {
    constexpr float nearest = 45.0F; /* metres */
    constexpr float farthest = 160.0F;
    flashIn -= seconds;
    if (flashIn > 0.0F) {
        return;
    }
    flashIn = randomBetween(3.0F, 9.0F);
    menu::natives::lightning.call();
    if (randomBelow(3) == 0) {
        explodeByNobodyAt(randomAround(Player::current().position(), nearest, farthest), ExplosionKind::Lightning,
                          1.0F);
        darkFor = randomBetween(2.0F, 8.0F);
    }
}

void updateTornadoes(float seconds) {
    tornadoIn -= seconds;
    if (tornadoIn <= 0.0F) {
        tornadoIn = randomBetween(50.0F, 90.0F);
        if (hasTornadoes) {
            tornado::send();
        }
    }
}

void frame() {
    constexpr float comes = 0.08F; /* in each second */
    constexpr float rises = 0.12F; /* metres per second */
    constexpr float sinks = 0.6F;
    constexpr float wind = 60.0F; /* metres per second */
    const float seconds = frameSeconds();
    strength = towards(strength, isOn ? 1.0F : 0.0F, (isOn ? comes : 1.0F) * seconds);
    level = towards(level, isOn ? static_cast<float>(flood) : 0.0F, (isOn ? rises : sinks) * seconds);
    if (level > 0.0F) {
        waterLevel::useNow(level);
    }
    if (!isOn) {
        blown.clear();
        return;
    }
    windSpeed::useNow(wind * (0.4F + (0.6F * strength)));
    updateGusts();
    updateLightning(seconds);
    updateTornadoes(seconds);
    if (darkFor > 0.0F) {
        darkFor -= seconds;
        powerCut::useNow();
    }
}

constexpr Setting settings[] = {
    {"hurricane_flood", flood, floodRange},
    {"hurricane_tornadoes", hasTornadoes, true},
};

} // namespace

void changed() {
    if (!areKnown(needs<World::weatherNeeds>)) {
        return;
    }
    if (isOn) {
        constexpr float firstTornado = 25.0F; /* seconds */
        tornadoIn = firstTornado;
        flashIn = 2.0F;
        darkFor = 0.0F;
        heading = randomBetween(0.0F, fullTurn);
        World::setWeather(Weather::Hurricane);
        showHelp("The hurricane is coming. The water rises slowly.");
    } else {
        World::resetWeather();
        showHelp("The hurricane is leaving, and the water sinks.");
    }
}

} // namespace hurricane

const Feature hurricaneFeature = {.settings = hurricane::settings, .frame = hurricane::frame};
