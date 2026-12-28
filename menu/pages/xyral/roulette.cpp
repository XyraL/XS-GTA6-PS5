#include "common/real_time.hpp"
#include "common/slow_motion.hpp"
#include "misc/photo.hpp"
#include "originals/originals.hpp"
#include "stats/bags.hpp"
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

void aroundPlayer(ExplosionKind kind, float damage) {
    constexpr int32_t amount = 6;
    constexpr float nearest = 14.0F;
    constexpr float farthest = 35.0F;
    for (int32_t i = 0; i < amount; i++) {
        explodeByNobodyAt(randomAround(Player::current().position(), nearest, farthest), kind, damage);
    }
}

/* The player's own lists have their places in this one, so new ones only go at its end. */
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
    {"CLEAN SLATE", good, [] { Player::current().setWantedLevel(0); }, needs<Player::wantedNeeds>},
    {"LIKE NEW", good, [] { repairVehicle(Player::current().vehicle()); }, needs<Vehicle::repairNeeds>, true},
    {"HURRICANE", odd, [] { changeSky(17, Weather::Hurricane); }, skyNeeds},
    {"SANDSTORM", odd, [] { changeSky(15, Weather::Sandstorm); }, skyNeeds},
    {"LIFT OFF", odd, [] { throwUp(Player::current().vehicle()); }, needs<Entity::velocityNeeds>, true},
    {"SPIN OUT", bad, [] { Player::current().vehicle().setSpin(0.0F, 0.0F, 7.0F); }, needs<natives::entitySpin>, true},
    {"FULL STOP", bad, [] { Player::current().vehicle().setVelocity({}); }, needs<natives::entitySetVelocity>, true},
    {"BOOM TOWN", bad, [] { aroundPlayer(ExplosionKind::Grenade, 1.0F); }, needs<natives::explosion>},
    {"FIVE STARS", bad, [] { Player::current().setWantedLevel(5); }, needs<Player::wantedNeeds>},
    {"NEW RIDE", odd, rideSwap::swapNow, needs<rideNeeds>, true},
    {"GOLD RUSH", good, midas::touchNearby, needs<nearbyNeeds, Vehicle::partNeeds>},
    {"CASH RAIN", good, [] { moneyRain::start(8); }, needs<Player::moneyNeeds, bagNeeds>},
};

/* --- Which of them can happen ---------------------------------------------------------------- */

constexpr int32_t ownLists = 3;
constexpr const char *listNames[] = {
    "Everything", "Good only", "Nothing bad", "Bad only", "My list 1", "My list 2", "My list 3", nullptr,
};
constexpr int32_t firstOwn = count(listNames) - 1 - ownLists;

int32_t list;
uint32_t leftOut[ownLists]; /* a bit for each event, so that a new list has all of them */
static_assert(count(events) <= 32, "there is a bit for each");

bool isInList(int32_t event) {
    const uint32_t color = events[event].color;
    switch (list) {
    case 0:
        return true;
    case 1:
        return color == good;
    case 2:
        return color != bad;
    case 3:
        return color == bad;
    default:
        return (leftOut[list - firstOwn] >> static_cast<uint32_t>(event) & 1U) == 0;
    }
}

/* --- The wheel ------------------------------------------------------------------------------- */

constexpr float resultSeconds = 4.0F;
constexpr IntRange everyRange = {.min = 10, .max = 180, .step = 5, .initial = 30};

bool isOn;
bool showsCountdown;
int32_t every; /* seconds */
float left;
int32_t last = -1; /* in events */
float shownFor;

bool canHappen(int32_t index) {
    const Event &event = events[index];
    return isInList(index) && areKnown(event.needs) && (!event.inVehicle || Player::current().vehicle());
}

/* Each of them is as likely, but not the same one twice in a row while there is another one. */
int32_t pick() {
    int32_t found = 0;
    int32_t chosen = -1;
    for (int32_t i = 0; i < count(events); i++) {
        if (i != last && canHappen(i) && randomBelow(++found) == 0) {
            chosen = i;
        }
    }
    return chosen < 0 && last >= 0 && canHappen(last) ? last : chosen;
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
    static RealTime realTime;
    const float passed = realTime.passed();
    shownFor -= shownFor > 0.0F ? passed : 0.0F;
    if (slowSeconds > 0.0F) {
        slowSeconds -= passed;
        slowMotion::useNow();
    }
    if (photoMode) { /* nothing on the picture, and no surprises */
        return;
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
    {"roulette_list", list, listNames, 0},
    {"roulette_left_out", leftOut},
};

/* --- The player's own lists ------------------------------------------------------------------ */

/* Choices, not toggles: "Everything off" would empty the lists. */
constexpr const char *placeNames[] = {"On the wheel", "Left out", nullptr};
constexpr int32_t rowsBefore = 4;

extern Page ownPage;

int32_t edited; /* which of the lists */
int32_t places[count(events)];
Item ownItems[rowsBefore + count(events)];

constexpr const char *ownNames[] = {"My list 1", "My list 2", "My list 3", nullptr};
static_assert(count(ownNames) == ownLists + 1, "one name for each list");

void readList() {
    for (int32_t i = 0; i < count(events); i++) {
        places[i] = static_cast<int32_t>(leftOut[edited] >> static_cast<uint32_t>(i) & 1U);
    }
}

void keepList() {
    uint32_t bits = 0;
    for (int32_t i = 0; i < count(events); i++) {
        bits |= static_cast<uint32_t>(places[i]) << static_cast<uint32_t>(i);
    }
    leftOut[edited] = bits;
}

void putAll(int32_t place) {
    for (int32_t &each : places) {
        each = place;
    }
    keepList();
}

void openOwn(const Page & /*page*/) {
    edited = list >= firstOwn ? list - firstOwn : edited;
    readList();
    ownItems[0] = Choice("List", edited, ownNames).withoutPosition().onChange(readList);
    ownItems[1] = Action("Put all on the wheel", [] { putAll(0); });
    ownItems[2] = Action("Leave all out", [] { putAll(1); }).about("Then put on the ones you want");
    ownItems[3] = Section("What can happen");
    for (int32_t i = 0; i < count(events); i++) {
        ownItems[rowsBefore + i] =
            Choice(events[i].name, places[i], placeNames).withoutPosition().onChange(keepList).needs(events[i].needs);
    }
}

Page ownPage = {.title = "My Lists", .items = ownItems, .opened = openOwn};

constexpr Item items[] = {
    Toggle("Chaos Roulette", isOn).icon(icons::cards).about("Spins again and again until you switch it off"),
    Number("Spin every", every, everyRange, " s").onChange([] { left = static_cast<float>(every); }),
    Toggle("Show countdown", showsCountdown),
    Choice("What can happen", list, listNames).about("Pick one of your own lists after you made it below"),
    Submenu("Make my own lists", ownPage).icon(icons::wrench).about("Three lists; choose what is on the wheel"),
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
        showHelp("Nothing on this list can happen now.");
        return;
    }
    last = next;
    shownFor = resultSeconds;
    events[next].run();
}

const Feature rouletteFeature = {.settings = settings, .frame = frame};

const Page roulettePage = {.title = "Chaos Roulette", .items = items};
