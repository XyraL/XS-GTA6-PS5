#include "check.hpp"
#include "core/spawn.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "xyral/xyral.hpp"

#include "common/map_mark.hpp"
#include "common/performance.hpp"
#include "common/screen_box.hpp"
#include "misc/misc.hpp"
#include "misc/photo.hpp"
#include "settings/settings.hpp"

#include "ol/ol.hpp"

#include <initializer_list>
#include <string>

using namespace ol;

namespace {

using Bar = test::Recorded<menu::natives::drawBar>;

Vec3 here = {.x = 1.5F, .y = -2.25F, .z = 30.0F};

void placePlayer();

void open(const char *page, const char *tab = "Vexx Menu") {
    test::openMenu();
    CHECK(test::choose(tab));
    CHECK(test::choose(page));
}

void start(const std::string &settings) {
    test::start(settings.c_str());
    placePlayer();
    Bar::use();
    test::put(
        menu::natives::screenPosition, +[](NativeContext *context) {
            static float place;
            place = place > 0.5F ? 0.1F : place + 0.1F; /* never the same one twice in a row */
            __builtin_memcpy(context->args[2].p, &place, sizeof place);
            __builtin_memcpy(context->args[3].p, &place, sizeof place);
            context->result[0].u = 1;
        });
}

/* Numbers as the settings file has them. */
std::string code(std::initializer_list<uint32_t> numbers) {
    constexpr const char *digits = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_";
    std::string text;
    for (const uint32_t number : numbers) {
        for (uint32_t shift = 36; shift > 0; shift -= 6) {
            text += digits[static_cast<uint64_t>(number) >> (shift - 6) & 0x3fU];
        }
    }
    return text;
}

/* The player is where the test wants. */
void placePlayer() {
    test::put(
        natives::entityPosition,
        +[](NativeContext *context) { __builtin_memcpy(context->result, &here, sizeof here); });
}

/* So many tenths of a second, in which the clock runs. */
void wait(int32_t tenths) {
    for (int32_t i = 0; i < tenths; i++) {
        test::game.clock += 100'000;
        test::frame();
    }
}

void drive(float east) {
    here.x = east;
    wait(1);
}

} // namespace

TEST(aRaceIsBuiltAndDriven) {
    start("race_laps=2\nrace_gate_width=10\n");
    open("Race & Stunt Maker");
    here = {.x = 100.0F, .y = 50.0F, .z = 10.0F};
    CHECK(test::choose("Start the race"));
    CHECK(test::game.help.find("two gates") != std::string::npos);
    CHECK(test::choose("Add a gate here"));
    here.x = 200.0F;
    CHECK(test::choose("Add a gate here"));
    here.x = 300.0F;
    CHECK(test::choose("Add a gate here"));
    CHECK(test::select("Track"));
    CHECK(test::shows("3 gates, 0 objects"));
    CHECK(test::choose("Remove the last gate"));
    CHECK(test::select("Track"));
    CHECK(test::shows("2 gates, 0 objects"));
    CHECK(test::choose("Start the race"));
    test::press(test::openCombo);
    wait(50);
    CHECK(test::shows("0:00.00")); /* it waits for gate 1 */
    drive(100.0F);
    drive(150.0F);
    CHECK(test::shows("GATE 2/2   LAP 1/2"));
    CHECK(Bar::count > 0);
    drive(203.0F);
    CHECK(test::shows("GATE 1/2   LAP 1/2"));
    drive(208.0F);
    drive(100.0F);
    CHECK(test::shows("GATE 2/2   LAP 2/2"));
    drive(200.0F);
    drive(100.0F);
    CHECK(test::shows("NEW BEST TIME"));
    CHECK(test::shows("0:00.6"));
    wait(110);
    CHECK(!test::shows("NEW BEST TIME"));
    test::openMenu();
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("race_track_1=000002000000000002") != std::string::npos);

    /* It is still there the next time, and a slower race does not count. */
    start(saved);
    here.x = 150.0F;
    open("Race & Stunt Maker");
    CHECK(test::select("Track"));
    CHECK(test::shows("2 gates, 0 objects"));
    CHECK(test::shows("0:00.6"));
    CHECK(test::choose("Start the race"));
    test::press(test::openCombo);
    drive(100.0F);
    wait(20);
    CHECK(test::shows("BEST 0:00.6"));
    drive(200.0F);
    drive(100.0F);
    drive(200.0F);
    drive(100.0F);
    CHECK(test::shows("FINISHED"));
}

TEST(aRaceCanGoOneWay) {
    start("race_kind=1\nrace_gate_width=10\nrace_track_1=" + code({3, 0, 0, 0, 1000, 0, 0, 2000, 0, 0, 3000}) + "\n");
    here = {.x = 0.0F, .y = 0.0F, .z = 0.0F};
    open("Race & Stunt Maker");
    CHECK(test::select("Track"));
    CHECK(test::shows("3 gates, 0 objects"));
    CHECK(test::choose("Start the race"));
    test::press(test::openCombo);
    drive(100.0F);
    drive(200.0F);
    CHECK(test::shows("GATE 3/3"));
    CHECK(!test::shows("LAP"));
    drive(300.0F);
    CHECK(test::shows("NEW BEST TIME"));
}

/* What somebody wrote into the file must not lead out of the lists. */
TEST(brokenTracksDoNoHarm) {
    start("race_track_1=" + code({4000000000, 99, 7, 7}) + "\nrace_track_2=" + code({24, 24, 1, 1}) +
          "\nrace_track=2\nroulette_left_out=" + code({UINT32_MAX, UINT32_MAX}) + "\nroulette_list=4\n");
    open("Race & Stunt Maker");
    CHECK(test::select("Track"));
    CHECK(test::shows("24 gates, 24 objects"));
    CHECK(test::choose("Show the track"));
    test::frames(50);
    CHECK(test::choose("Add a gate here"));
    CHECK(test::game.help.find("full") != std::string::npos);
    CHECK(test::choose("Clear this track"));
    CHECK(test::choose("Clear this track"));
    CHECK(test::select("Track"));
    CHECK(test::shows("0 gates, 0 objects"));
    CHECK(test::select("Track"));
    test::press(buttons::padLeft);
    CHECK(test::shows("0 gates, 0 objects"));
    for (int32_t i = 0; i < 20; i++) {
        spinRoulette();
        test::frame();
    }
    CHECK(test::game.help.find("Nothing on this list") != std::string::npos);
}

TEST(aFullTrackIsKeptWhole) {
    using Object = test::FakeEntities<3>;
    start("race_ahead=10\n");
    Object::use(EntityKind::Object);
    test::put(
        natives::surfaceHeight, +[](NativeContext *context) {
            constexpr float ground = 29.0F;
            __builtin_memcpy(context->args[3].p, &ground, sizeof ground);
            context->result[0].u = 1;
        });
    test::putRest(needs<propNeeds, menu::natives::entityHold, natives::entityKeep, Entity::removeNeeds>);
    here = {.x = -1234.5F, .y = 2345.6F, .z = 30.0F};
    open("Race & Stunt Maker");
    for (int32_t i = 0; i < 24; i++) {
        CHECK(test::choose("Add a gate here"));
        here.x += 20.0F;
        CHECK(test::choose("Place it"));
    }
    CHECK(test::select("Track"));
    CHECK(test::shows("24 gates, 24 objects"));
    CHECK(test::choose("Place it"));
    CHECK(test::game.help.find("24 objects") != std::string::npos);
    CHECK(test::choose("Remove the last object"));
    CHECK(test::select("Track"));
    CHECK(test::shows("24 gates, 23 objects"));
    CHECK(test::choose("Place it"));
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    start(saved);
    open("Race & Stunt Maker");
    CHECK(test::select("Track"));
    CHECK(test::shows("24 gates, 24 objects"));
    CHECK(test::select("Laps")); /* it only saves what changed */
    test::press(buttons::padRight);
    test::press(test::openCombo);
    const auto line = [](const std::string &text) {
        const size_t at = text.find("race_track_1=");
        return text.substr(at, text.find('\n', at) - at);
    };
    CHECK_EQUAL(line(test::game.saved), line(saved));
    CHECK(line(saved).size() > 1000);
    here = {.x = 1.5F, .y = -2.25F, .z = 30.0F};
}

TEST(everythingOffEndsTheRace) {
    start("race_track_1=" + code({2, 0, 0, 0, 1000, 0, 0, 2000}) + "\n");
    open("Race & Stunt Maker");
    CHECK(test::choose("Start the race"));
    test::press(test::openCombo);
    wait(2);
    CHECK(test::shows("GATE 1/2"));
    switchAllOff();
    wait(2);
    CHECK(!test::shows("GATE 1/2"));
}

TEST(theRouletteKeepsToAList) {
    using Explosion = test::Recorded<natives::explosion>;
    using WeatherSet = test::Recorded<natives::weatherSet>;
    static constexpr int32_t noon[3] = {12, 0, 0};
    test::start();
    Explosion::use();
    WeatherSet::use();
    test::putRest(needs<World::timeNeeds, World::weatherNeeds>);
    test::put(addresses::clock, noon);
    open("Chaos Roulette");
    CHECK(test::choose("Make my own lists"));
    CHECK(test::choose("Leave all out"));
    CHECK(test::select("FOG"));
    test::press(buttons::padRight);
    test::press(buttons::circle);
    CHECK(test::select("What can happen"));
    for (int32_t i = 0; i < 4; i++) {
        test::press(buttons::padRight);
    }
    CHECK(test::shows("My list 1"));
    test::press(test::openCombo);
    for (int32_t i = 0; i < 20; i++) {
        spinRoulette();
        test::frame();
        CHECK(test::shows("FOG"));
    }
    CHECK_EQUAL(WeatherSet::count, 20);
    CHECK_EQUAL(Explosion::count, 0);
    const std::string saved = test::game.saved;
    CHECK(saved.find("roulette_list=4") != std::string::npos);
    CHECK(saved.find("roulette_left_out=") != std::string::npos);
    switchAllOff(); /* must not empty the list */
    spinRoulette();
    test::frame();
    CHECK(test::shows("FOG"));
}

TEST(photoModeNearlyStopsTheWorld) {
    using Scale = test::Recorded<menu::natives::timeScale>;
    using Rotation = test::Recorded<menu::natives::cameraSetRotation>;
    using Destroy = test::Recorded<menu::natives::cameraDestroy>;
    start("photo_tilt=30\n");
    Scale::use();
    Rotation::use();
    test::putRest(needs<cameraNeeds, natives::sceneFocus, natives::entityFreeze, natives::focusClear>);
    switchAllOff(); /* another test may have left its camera on */
    test::frame();
    Destroy::use();
    open("Photo Mode", "Camera & HUD Menu");
    CHECK(test::choose("Photo mode"));
    CHECK(photoMode);
    CHECK_EQUAL(photoTilt, 0); /* a new picture starts straight */
    test::frames(3);
    CHECK(Scale::count > 0);
    CHECK(Scale::args[0].f > 0.0F && Scale::args[0].f < 0.1F);
    photoTilt = 90;
    test::frames(2);
    CHECK(Rotation::argument<Vec3>(1).y > 1.5F);
    const int32_t bars = Bar::count;
    CHECK(test::select("Cinema bars"));
    test::press(buttons::padRight);
    CHECK(Bar::count > bars);
    switchAllOff();
    test::frames(3);
    CHECK(!photoMode);
    CHECK_EQUAL(Destroy::count, 1);
    CHECK(Scale::args[0].f > 0.9F);
}

TEST(performanceModeThinsTheStreets) {
    using Traffic = test::Recorded<menu::natives::trafficDensity>;
    using People = test::Recorded<menu::natives::peopleDensity>;
    static float scale;
    static uint8_t blur[2];
    scale = 1.0F;
    blur[0] = blur[1] = 1;
    test::start("people_density=20\n");
    Traffic::use();
    People::use();
    test::put(menu::addresses::trafficScale, &scale);
    test::put(menu::addresses::motionBlurOn, &blur);
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Performance mode"));
    test::frames(2);
    CHECK(Traffic::args[0].f > 0.39F && Traffic::args[0].f < 0.41F);
    CHECK(People::args[0].f > 0.19F && People::args[0].f < 0.21F); /* the player chose even fewer */
    CHECK_EQUAL(blur[0], 0);
    test::press(test::openCombo);
    test::frames(2);
    CHECK(test::shows("  FPS"));
    switchAllOff();
    test::frames(2);
    CHECK(!performanceMode);
    CHECK_EQUAL(blur[0], 1);
    const int32_t before = Traffic::count;
    test::frames(5);
    CHECK_EQUAL(Traffic::count, before);
}
