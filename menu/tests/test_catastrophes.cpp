#include "check.hpp"
#include "fake_street.hpp"
#include "recorded.hpp"
#include "world/disasters.hpp"

#include "common/map_mark.hpp"
#include "particles/particles.hpp"
#include "world/pulled_objects.hpp"

#include "ol/ol.hpp"

/* Tornadoes, earthquakes and the hurricane. */

using namespace ol;

namespace {

using Street = FakeStreet;
using SetVelocity = test::Recorded<natives::entitySetVelocity>;
using Shake = test::Recorded<menu::natives::cameraShake>;
using StopShake = test::Recorded<menu::natives::cameraStopShake>;
using WaterHeight = test::Recorded<menu::natives::waterHeight>;
using Wind = test::Recorded<menu::natives::windSet>;
using Lightning = test::Recorded<menu::natives::lightning>;
using Lamps = test::Recorded<menu::natives::lampsOut>;
using WeatherSet = test::Recorded<natives::weatherSet>;
using WeatherClear = test::Recorded<natives::weatherClear>;
using AddMark = test::Recorded<menu::natives::mapMarkAdd>;

constexpr int32_t perSecond = 30; /* frames */

/* What a disaster of the test before may have left behind. */
void endAll() {
    tornado::isOn = false;
    tornado::endAll();
    earthquake::keepsComing = false;
    earthquake::stop();
    hurricane::isOn = false;
}

void start(const char *settings = "") {
    test::start(settings);
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    SetVelocity::use();
    Shake::use();
    StopShake::use();
    WaterHeight::use();
    Wind::use();
    Lightning::use();
    Lamps::use();
    WeatherSet::use();
    WeatherClear::use();
    AddMark::use();
    test::putRest(needs<pulledObjectNeeds, natives::explosion, natives::entityHeight, menu::natives::pedCower,
                        World::weatherNeeds, menu::natives::entityWake, nearbyNeeds, Entity::velocityNeeds>);
    endAll();
    test::frames(1200); /* until the water of the last one is gone */
    WaterHeight::use();
    test::openMenu();
    CHECK(test::choose("World Menu"));
    CHECK(test::choose("Natural disasters"));
}

float metres() {
    return WaterHeight::args[0].f;
}

} // namespace

TEST(anEarthquakeShakesAndEnds) {
    start("quake_starts_fires=0\n");
    Street::addCar();
    CHECK(test::choose("Start an earthquake"));
    test::frames(120);
    CHECK(Shake::count >= 1);
    CHECK_EQUAL(Shake::args[0].u, 0xec6aa82dU);
    CHECK(SetVelocity::count >= 1);
    const int32_t stopped = StopShake::count;
    CHECK(test::choose("Stop all disasters"));
    test::frames(10);
    CHECK_EQUAL(StopShake::count, stopped + 1);
    SetVelocity::use();
    test::frames(300);
    CHECK_EQUAL(SetVelocity::count, 0);
}

TEST(anEarthquakeHasTwoAftershocks) {
    start("quake_starts_fires=0\n");
    CHECK(test::choose("Start an earthquake"));
    const int32_t before = StopShake::count;
    test::frames(perSecond * 140);
    CHECK_EQUAL(StopShake::count, before + 3);
}

TEST(aHurricaneFloodsAndTheWaterGoesDown) {
    start("hurricane_flood=2\nhurricane_tornadoes=0\n");
    CHECK(test::choose("Hurricane"));
    CHECK_EQUAL(WeatherSet::count, 1);
    test::frames(perSecond * 40);
    CHECK(metres() > 1.5F);
    CHECK(metres() <= 2.0F);
    CHECK(Wind::args[0].f > 40.0F);
    CHECK(Lightning::count >= 3);
    CHECK(test::choose("Hurricane"));
    CHECK(WeatherClear::count >= 1);
    test::frames(perSecond * 10);
    CHECK_EQUAL(metres(), 0.0F);
    CHECK(Wind::args[0].f < 0.0F); /* the game's own wind again */
}

TEST(aTornadoTakesTheCarsItReaches) {
    start("tornado_strength=5\n");
    test::putRest(needs<particleNeeds, mapMarkNeeds>);
    const Vehicle car = Street::addCar();
    CHECK(test::choose("Tornado"));
    int32_t frames = 0;
    for (; frames < perSecond * 60 && SetVelocity::count == 0; frames++) {
        test::frame();
    }
    CHECK(SetVelocity::count > 0); /* it comes after the player, who stands beside the car */
    CHECK(car);
    CHECK(frames > 60); /* from far away */
    CHECK(test::choose("Stop all disasters"));
    SetVelocity::use();
    test::frames(60);
    CHECK_EQUAL(SetVelocity::count, 0);
}
