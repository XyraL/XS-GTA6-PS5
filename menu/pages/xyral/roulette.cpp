#include "common/slow_motion.hpp"
#include "vehicle/vehicle.hpp"
#include "world/world.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

namespace {

constexpr float radius = 60.0F; /* metres around the player */

/* --- Fireworks ------------------------------------------------------------------------------- */

int32_t rocketsLeft;
Task rockets;

void launchRocket() {
    constexpr float nearest = 12.0F;
    constexpr float farthest = 45.0F;
    const Vec3 up = {.z = randomBetween(28.0F, 48.0F)};
    explodeByNobodyAt(randomAround(Player::current().position(), nearest, farthest) + up, ExplosionKind::Firework,
                      0.0F);
    if (--rocketsLeft <= 0) {
        rockets.cancel();
    }
}

/* --- What can happen ------------------------------------------------------------------------- */

float slowSeconds;

void throwUp(const Entity &entity) {
    constexpr Vec3 up = {.z = 1.0F};
    constexpr float speed = 18.0F; /* metres per second */
    entity.push(up, speed);
}

void changeSky(int32_t hour, Weather weather) {
    World::setTime({.hour = hour});
    World::setWeather(weather, false);
}

struct Event {
    const char *name;
    uint32_t color;
    void (*run)();
    const OffsetId *needs;
    bool inVehicle = false; /* only for a player in one */
};

constexpr uint32_t good = 0x5CE07A;
constexpr uint32_t bad = 0xFF4B4B;
constexpr uint32_t odd = 0xFFC83C;

constexpr const OffsetId *skyNeeds = needs<World::timeNeeds, World::weatherNeeds>;

constexpr Event events[] = {
    {"FIREWORKS", good, [] { startFireworks(12); }, needs<natives::explosion>},
    {"FREE CAR", good, spawnFastCar, needs<vehicleNeeds>},
    {"FULL HEALTH", good, [] { Player::current().heal(); }, needs<Person::healthNeeds>},
    {"MIAMI SUNSHINE", good, [] { changeSky(12, Weather::Sunny); }, skyNeeds},
    {"MIDNIGHT STORM", odd, [] { changeSky(0, Weather::Thunderstorm); }, skyNeeds},
    {"FOG", odd, [] { changeSky(6, Weather::Fog); }, skyNeeds},
    {"SLOW MOTION", odd, [] { slowSeconds = 6.0F; }, needs<menu::natives::timeScale>},
    {"FLYING CARS", odd, [] { eachNear(EntityKind::Vehicle, radius, throwUp); },
     needs<nearbyNeeds, Entity::velocityNeeds>},
    {"TURBO", odd, [] { Player::current().vehicle().push(Player::current().vehicle().forward(), 35.0F); },
     needs<Entity::velocityNeeds>, true},
    {"POWER CUT", bad, [] { eachNear(EntityKind::Vehicle, radius, cutEngine); },
     needs<nearbyNeeds, natives::vehicleStartEngine>},
    {"THREE STARS", bad, [] { Player::current().setWantedLevel(3); }, needs<Player::wantedNeeds>},
};

/* --- The wheel ------------------------------------------------------------------------------- */

constexpr float resultSeconds = 4.0F;
constexpr IntRange everyRange = {.min = 10, .max = 180, .step = 5, .initial = 30};

bool isOn;
bool showsCountdown;
int32_t every; /* seconds */
float left;
int32_t last = -1; /* in events */
float shownFor;

bool canHappen(const Event &event) {
    return areKnown(event.needs) && (!event.inVehicle || Player::current().vehicle());
}

/* Each of them is as likely, but never the same one twice in a row. */
int32_t pick() {
    int32_t found = 0;
    int32_t chosen = -1;
    for (int32_t i = 0; i < count(events); i++) {
        if (i != last && canHappen(events[i]) && randomBelow(++found) == 0) {
            chosen = i;
        }
    }
    return chosen;
}

/* Real seconds since the frame before. A pause or a loading screen does not count. */
float secondsPassed() {
    constexpr uint64_t longest = 250'000; /* microseconds */
    static uint64_t before;
    const uint64_t now = clockMicroseconds();
    const uint64_t passed = now > before ? now - before : 0;
    before = now;
    return static_cast<float>(passed < longest ? passed : longest) / 1'000'000.0F;
}

void draw() {
    constexpr TextBox box = {.x = 1220.0F, .y = 90.0F, .width = 1400.0F, .height = 110.0F, .align = Align::Center};
    if (shownFor > 0.0F && last >= 0) {
        const TextSpan spans[] = {
            {.text = events[last].name, .size = 74, .color = events[last].color, .font = TextFont::Headline},
        };
        showOverlayText(box, spans);
        return;
    }
    if (!isOn || !showsCountdown) {
        return;
    }
    constexpr float soon = 5.0F;
    char number[16];
    TextWriter(number).append(static_cast<int32_t>(left) + 1);
    const TextSpan spans[] = {
        {.text = "ROULETTE  ", .size = 34, .color = 0xFF5FB4},
        {.text = number, .size = left < soon ? 60 : 42, .color = left < soon ? bad : 0xFFFFFF},
    };
    showOverlayText(box, spans);
}

void frame() {
    const float passed = secondsPassed();
    shownFor -= shownFor > 0.0F ? passed : 0.0F;
    if (slowSeconds > 0.0F) {
        slowSeconds -= passed;
        slowMotion::useNow();
    }
    if (!isOn) {
        left = static_cast<float>(every);
    } else if (left -= passed; left <= 0.0F) {
        spinRoulette();
    }
    draw();
}

/* It does not go on by itself when the game starts again. */
constexpr Setting settings[] = {
    {"roulette_every", every, everyRange},
    {"roulette_countdown", showsCountdown, true},
};

constexpr Item items[] = {
    Toggle("Chaos Roulette", isOn).icon(icons::cards).about("Spins again and again until you switch it off"),
    Number("Spin every", every, everyRange, " s").onChange([] { left = static_cast<float>(every); }),
    Toggle("Show countdown", showsCountdown),
    Action("Spin now", spinRoulette).icon(icons::star),
};

} // namespace

void startFireworks(int32_t amount) {
    rocketsLeft = amount;
    rockets.cancel();
    rockets = Scheduler::every({.seconds = 0.35F}, launchRocket);
}

void spawnFastCar() {
    constexpr VehicleModel cars[] = {
        VehicleModel::Infernus96, VehicleModel::Cheetah95, VehicleModel::CometS2,
        VehicleModel::Banshee,    VehicleModel::Sultan,
    };
    spawnVehicle(cars[randomBelow(count(cars))]);
}

void spinRoulette() {
    left = static_cast<float>(every);
    const int32_t next = pick();
    if (next < 0) {
        return;
    }
    last = next;
    shownFor = resultSeconds;
    events[next].run();
}

const Feature rouletteFeature = {.settings = settings, .frame = frame};

const Page roulettePage = {.title = "Chaos Roulette", .items = items};
