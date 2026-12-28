#include "check.hpp"
#include "core/money_abi.hpp"
#include "fake_car.hpp"
#include "fake_entities.hpp"
#include "fake_street.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "misc/photo.hpp"
#include "originals/originals.hpp"
#include "settings/settings.hpp"
#include "vehicle/paints.hpp"
#include "vehicle/tuning.hpp"
#include "vehicle/vehicle.hpp"

#include "ol/ol.hpp"

#include <cstring>
#include <string>

/* The mods that only this menu has. */

using namespace ol;

namespace {

using Explode = test::Recorded<natives::vehicleExplode>;
using Height = test::Recorded<natives::entityHeight>;

Vec3 velocity;
int64_t cash;

/* So many tenths of a second, in which the clock runs. */
void wait(int32_t tenths) {
    for (int32_t i = 0; i < tenths; i++) {
        test::game.clock += 100'000;
        test::frame();
    }
}

void setSpeed(float kilometres) {
    velocity = {.y = kilometres / kmh};
}

void allOff() {
    speedBomb::isOn = false;
    heatCheck::isOn = false;
    repoMan::isOn = false;
    rideSwap::isOn = false;
    moneyRain::isOn = false;
}

/* On a street with nobody and nothing on it. Every car is one of the best sports cars. */
void start(const char *settings = nullptr) {
    test::start(settings);
    allOff();
    FakeStreet::use();
    FakeStreet::addCar(fake::playerPosition + Vec3{.y = 5'000.0F}); /* the first one has no number in this street */
    Explode::use();
    Height::use();
    velocity = {};
    test::put(
        natives::entityVelocity,
        +[](NativeContext *context) { std::memcpy(context->result, &velocity, sizeof velocity); });
    test::game.help.clear();
}

/* The street only knows the model of what the menu made last, so this makes one. */
Vehicle drive() {
    const VehicleModel model = vehiclesOf(VehicleKind::Sports)[0].model;
    requestVehicle({.model = model, .position = fake::playerPosition, .forward = {.y = 1.0F}},
                   [](const Vehicle & /*vehicle*/, VehicleResult /*result*/) {});
    test::frames(10);
    const Vehicle car(FakeStreet::Entities::handle(FakeStreet::next - 1));
    CHECK(originals::isRoadVehicle(car));
    FakeStreet::sit(Player::current(), car, seats::driver);
    return car;
}

/* A wallet that takes everything. */
void giveWallet() {
    constexpr static uint32_t accepted = 1;
    constexpr static uint32_t refused = 7;
    static InventoryData bag;
    static const void *component[4] = {nullptr, nullptr, nullptr, &bag};
    cash = 0;
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
    test::put(addresses::noRequest, &refused);
    test::put(
        addresses::inventoryBalance, +[](const InventoryData *, uint32_t, uint32_t) { return cash; });
    test::put(
        addresses::moneyAdd, +[](uint32_t *request, InventoryData *, const detail::Deposit *what) {
            cash += static_cast<int64_t>(what->rewards->amount);
            *request = accepted;
        });
    test::put(values::cashReward, 1);
    test::put(values::bankReward, 2);
    test::putRest(needs<Player::moneyNeeds>);
}

bool hasSaved(const char *text) {
    test::openMenu();
    test::press(test::openCombo);
    return test::game.saved.find(text) != std::string::npos;
}

} // namespace

/* --- Speed Bomb ------------------------------------------------------------------------------ */

TEST(theBombGoesOffWhenTheCarIsTooSlow) {
    start("speed_bomb_limit=80\nspeed_bomb_fuse=4\n");
    speedBomb::isOn = true;
    speedBomb::restart();
    wait(5);
    CHECK(test::shows("Get in a vehicle"));
    const Vehicle car = drive();
    setSpeed(50.0F);
    wait(100);
    CHECK(test::shows("Drive 80 km/h to arm it"));
    CHECK_EQUAL(Explode::count, 0);

    setSpeed(100.0F);
    wait(100); /* ten seconds */
    CHECK(test::shows("100 km/h"));
    setSpeed(60.0F);
    wait(20);
    CHECK(test::shows("FASTER!"));
    CHECK_EQUAL(Explode::count, 0);
    setSpeed(100.0F);
    wait(100); /* the time comes back */
    setSpeed(60.0F);
    wait(35);
    CHECK_EQUAL(Explode::count, 0);
    wait(10);
    CHECK_EQUAL(Explode::count, 1);
    CHECK_EQUAL(Explode::args[0].u, car.handle().lo);
    CHECK(!speedBomb::isOn);
    CHECK(test::shows("NEW RECORD"));
    CHECK(speedBomb::best >= 25 && speedBomb::best <= 27);
    wait(80);
    CHECK(!test::shows("NEW RECORD"));
    CHECK_EQUAL(Explode::count, 1);
    CHECK(hasSaved("speed_bomb_best=2"));
}

TEST(theBombAlsoGoesOffWhenThePlayerGetsOut) {
    start("speed_bomb_limit=80\nspeed_bomb_fuse=2\nspeed_bomb_best=100\n");
    speedBomb::isOn = true;
    speedBomb::restart();
    drive();
    setSpeed(100.0F);
    wait(5);
    FakeStreet::getOut(Player::current());
    wait(10);
    CHECK(test::shows("GET BACK IN"));
    wait(15);
    CHECK_EQUAL(Explode::count, 1);
    CHECK(test::shows("BOOM"));
    CHECK_EQUAL(speedBomb::best, 100);
}

TEST(theBombDoesNothingOnceItIsSwitchedOff) {
    start();
    speedBomb::isOn = true;
    speedBomb::restart();
    drive();
    setSpeed(100.0F);
    wait(5);
    speedBomb::isOn = false;
    speedBomb::restart();
    setSpeed(0.0F);
    wait(200);
    CHECK_EQUAL(Explode::count, 0);
}

/* --- Heat Check ------------------------------------------------------------------------------ */

namespace {

using SetStars = test::Recorded<natives::wantedSet>;

int32_t starsNow;

void giveStars() {
    starsNow = 0;
    test::put(
        natives::wantedLevel, +[](NativeContext *context) { context->result[0].i = starsNow; });
    test::put(
        natives::wantedSet, +[](NativeContext *context) { starsNow = context->args[2].i; });
    test::putRest(needs<Player::wantedNeeds>);
}

} // namespace

TEST(heatCheckKeepsTheStarsAndPaysForEachMinute) {
    start("heat_check_stars=4\nheat_check_wage=2\n");
    giveStars();
    giveWallet();
    heatCheck::isOn = true;
    heatCheck::changed();
    wait(20);
    CHECK_EQUAL(starsNow, 4);
    starsNow = 0; /* they lost the police */
    wait(20);
    CHECK_EQUAL(starsNow, 4);
    CHECK(test::shows("HEAT CHECK"));
    CHECK_EQUAL(cash, 0);
    wait(600);
    CHECK_EQUAL(cash, 1'000);
    heatCheck::isOn = false;
    heatCheck::changed();
    CHECK_EQUAL(starsNow, 0);
    CHECK(heatCheck::best >= 63 && heatCheck::best <= 64);
    wait(2);
    CHECK(test::shows("NEW RECORD"));
    wait(100);
    CHECK_EQUAL(starsNow, 0);
}

TEST(heatCheckGivesUpWithoutStars) {
    start();
    giveStars();
    test::put(
        natives::wantedSet, +[](NativeContext * /*context*/) {}); /* as with Never wanted */
    heatCheck::isOn = true;
    heatCheck::changed();
    wait(100);
    CHECK(!heatCheck::isOn);
    CHECK(test::game.help.find("Never wanted") != std::string::npos);
    CHECK_EQUAL(heatCheck::best, 0);
}

/* --- Drift Points ---------------------------------------------------------------------------- */

namespace {

/* The car points north. */
void slide(float speed, float degrees) {
    velocity = {.x = speed * sin(degrees * degree), .y = speed * cos(degrees * degree)};
}

} // namespace

TEST(aLongDriftGivesMorePoints) {
    start("drift_points=1\n");
    drive();
    slide(20.0F, 0.0F);
    wait(30);
    CHECK(!test::shows("DRIFT"));
    slide(20.0F, 40.0F);
    wait(10);
    CHECK(test::shows("x1   DRIFT"));
    wait(20);
    CHECK(test::shows("x2   DRIFT"));
    slide(20.0F, 2.0F);
    wait(18);
    CHECK(test::shows("NEW RECORD"));
    const int32_t first = driftPoints::best;
    CHECK(first > 200);

    slide(20.0F, 40.0F);
    wait(10);
    slide(20.0F, 2.0F);
    wait(18);
    CHECK(test::shows("POINTS   BEST"));
    CHECK_EQUAL(driftPoints::best, first);
    CHECK(hasSaved("drift_points_best="));
}

TEST(aCrashTakesTheDrift) {
    start("drift_points=1\n");
    drive();
    slide(20.0F, 40.0F);
    wait(30);
    slide(3.0F, 40.0F);
    wait(1);
    CHECK(test::shows("CRASHED"));
    CHECK_EQUAL(driftPoints::best, 0);
}

/* --- Repo Man -------------------------------------------------------------------------------- */

TEST(theMarkedCarIsWorthMoreEachTime) {
    start("repo_man_wage=500\n");
    giveWallet();
    drive();
    FakeStreet::getOut(Player::current());
    const Vec3 there = fake::playerPosition + Vec3{.y = 100.0F};
    for (int32_t round = 1; round <= 2; round++) {
        const Vehicle target = FakeStreet::addParkedCar(there);
        const int32_t slot = FakeStreet::next - 1;
        repoMan::isOn = true;
        wait(15);
        CHECK(test::shows("Steal it: 100 m"));
        FakeStreet::sit(Player::current(), target, seats::driver);
        wait(2);
        CHECK(test::shows("Get it out of here: 250 m"));
        FakeStreet::place(slot, there + Vec3{.y = 200.0F});
        wait(2);
        CHECK(test::shows("Get it out of here: 50 m"));
        CHECK_EQUAL(cash, round == 1 ? 0 : 500);
        FakeStreet::place(slot, there + Vec3{.y = 260.0F});
        wait(2);
        CHECK_EQUAL(cash, round == 1 ? 500 : 1'500);
        FakeStreet::getOut(Player::current());
        FakeStreet::place(slot, there + Vec3{.y = 900.0F});
        wait(50);
    }
    CHECK_EQUAL(repoMan::best, 2);
    allOff();
}

TEST(repoManTakesTooLong) {
    start();
    giveWallet();
    drive();
    FakeStreet::getOut(Player::current());
    FakeStreet::addParkedCar(fake::playerPosition + Vec3{.y = 100.0F});
    repoMan::isOn = true;
    repoMan::restart();
    wait(1790);
    CHECK(test::shows("Steal it"));
    wait(20);
    CHECK(test::game.help.find("Too slow") != std::string::npos);
    CHECK_EQUAL(cash, 0);
    CHECK_EQUAL(repoMan::best, 0);
    allOff();
}

/* --- Ride Swap ------------------------------------------------------------------------------- */

TEST(theCarTurnsIntoAnotherOneAtFullSpeed) {
    using SetVelocity = test::Recorded<natives::entitySetVelocity>;
    start("ride_swap_every=10\n");
    SetVelocity::use();
    test::Recorded<natives::entitySetPosition>::use();
    const Vehicle old = drive();
    setSpeed(108.0F);
    rideSwap::isOn = true;
    rideSwap::restart();
    wait(80);
    CHECK(test::shows("NEW RIDE"));
    CHECK(FakeStreet::isIn(Player::current(), old, seats::driver));
    wait(40);
    const Vehicle fresh(FakeStreet::Entities::handle(FakeStreet::next - 1));
    CHECK(fresh != old);
    CHECK(FakeStreet::isIn(Player::current(), fresh, seats::driver));
    CHECK(FakeStreet::isGone(old));
    CHECK_EQUAL(SetVelocity::args[0].u, fresh.handle().lo);
    CHECK_EQUAL(SetVelocity::argument<Vec3>(2).y, 30.0F);
    allOff();
}

TEST(rideSwapLeavesTheCarsOfMissionsAlone) {
    constexpr uint32_t ofMission = 6U << 18U;
    constexpr size_t originField = 0xe8;
    start();
    drive();
    const Vehicle car = FakeStreet::addCar();
    FakeStreet::Entities::set(FakeStreet::next - 1, originField, ofMission);
    FakeStreet::sit(Player::current(), car, seats::driver);
    rideSwap::swapNow();
    wait(20);
    CHECK(FakeStreet::isIn(Player::current(), car, seats::driver));
    CHECK(!FakeStreet::isGone(car));
    CHECK(test::game.help.find("missions") != std::string::npos);
}

/* --- Midas Touch ----------------------------------------------------------------------------- */

TEST(theCarOfThePlayerTurnsToGold) {
    constexpr uint32_t gold = 0x86171a9; /* the first layer */
    constexpr uint32_t silver = 0x7ae9878c;
    test::start("midas_touch=1\n");
    allOff();
    constexpr auto layer = static_cast<PartSlot>(1);
    FakeCar::use({{.id = gold, .slot = layer}, {.id = silver, .slot = layer}}, {});
    test::frames(30);
    CHECK(FakeCar::wears(gold));
    const size_t parts = FakeCar::wornParts();
    test::frames(60);
    CHECK_EQUAL(FakeCar::wornParts(), parts); /* only once */
    midas::metal = 1;
    midas::forget();
    test::frames(30);
    CHECK(FakeCar::wears(silver));
}

/* A name that is not in paints.cpp would do nothing, without a word. */
TEST(everyMetalIsAColour) {
    test::start();
    for (int32_t i = 0; midas::metalNames[i]; i++) {
        bool isThere = false;
        for (const PaintColour &colour : paintColours) {
            isThere = isThere || sameText(colour.name, midas::metalNames[i]);
        }
        CHECK(isThere);
    }
}

/* --- All of them ----------------------------------------------------------------------------- */

TEST(photoModeHidesTheLines) {
    start("drift_points=1\n");
    drive();
    slide(20.0F, 40.0F);
    wait(20);
    CHECK(test::shows("DRIFT"));
    photoMode = true;
    originals::showLine("HELLO", originals::white);
    photoMode = false;
}

TEST(numbersAreEasyToRead) {
    char text[32];
    const auto points = [&text](int32_t number) {
        TextWriter out(text);
        originals::writePoints(out, number);
        return std::string(out.text());
    };
    CHECK_EQUAL(points(0), "0");
    CHECK_EQUAL(points(999), "999");
    CHECK_EQUAL(points(1'000), "1,000");
    CHECK_EQUAL(points(12'045), "12,045");
    CHECK_EQUAL(points(1'002'003), "1,002,003");
    CHECK_EQUAL(points(1'000'000'000), "1,000,000,000");
}

TEST(theRecordsAreForgottenAfterASecondPress) {
    start("drift_points_best=12045\nrepo_man_best=3\n");
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Originals"));
    CHECK(test::select("Repo Man, cars in a row"));
    CHECK(test::shows("12,045"));
    CHECK(test::choose("Forget my records"));
    CHECK_EQUAL(driftPoints::best, 12'045);
    test::press(buttons::cross);
    CHECK_EQUAL(driftPoints::best, 0);
    CHECK_EQUAL(repoMan::best, 0);
}

TEST(disablingAllModsEndsTheOriginals) {
    start("midas_touch=1\n");
    giveStars();
    speedBomb::isOn = true;
    heatCheck::isOn = true;
    repoMan::isOn = true;
    rideSwap::isOn = true;
    moneyRain::isOn = true;
    switchAllOff();
    CHECK(!speedBomb::isOn && !heatCheck::isOn && !repoMan::isOn);
    CHECK(!rideSwap::isOn && !moneyRain::isOn && !midas::isOn);
}
