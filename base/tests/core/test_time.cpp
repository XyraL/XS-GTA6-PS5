#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

/* The clock and the weather of World. */

using namespace ol;

TEST(readsAndSetsTheClock) {
    using TimeSet = test::Recorded<natives::timeSet>;
    using TimeAdd = test::Recorded<natives::timeAdd>;
    using TimeSpeed = test::Recorded<natives::timeSpeed>;
    static constexpr int32_t clock[] = {14, 30, 12};
    test::start();
    CHECK_EQUAL(World::time().hour, 0); /* a version without a clock */
    TimeSet::use();
    TimeAdd::use();
    TimeSpeed::use();
    test::put(addresses::clock, clock);
    CHECK_EQUAL(World::time().hour, 14);
    CHECK_EQUAL(World::time().minute, 30);

    World::setTime({.hour = 21, .minute = 5});
    CHECK_EQUAL(TimeSet::args[0].i, 21);
    CHECK_EQUAL(TimeSet::args[1].i, 5);
    World::addHours(-2);
    CHECK_EQUAL(TimeAdd::args[0].i, -2);
    World::setMinuteLength(World::realMinute);
    CHECK_EQUAL(TimeSpeed::args[0].i, 60000);
}

TEST(changesTheWeather) {
    using WeatherSet = test::Recorded<natives::weatherSet>;
    using WeatherClear = test::Recorded<natives::weatherClear>;
    test::start();
    WeatherSet::use();
    WeatherClear::use();
    World::setWeather(Weather::Fog);
    CHECK_EQUAL(WeatherSet::args[0].u, textKeyOf("fog"));
    CHECK_EQUAL(WeatherSet::args[2].u, 1);
    World::setWeather(Weather::Rain, false);
    CHECK_EQUAL(WeatherSet::args[2].u, 0);
    CHECK_EQUAL(WeatherClear::count, 0);
    World::resetWeather();
    CHECK_EQUAL(WeatherClear::count, 1);
}

namespace {

struct Measured {
    uint32_t ticks = 0;
    int32_t seconds = 0; /* that isTick(30) told */
    int32_t tasks = 0;   /* with {.frames = 30} */
};

/* Ten seconds in which each frame takes this long, and every other one as much longer as the next is shorter. */
Measured tenSeconds(int64_t frame, int64_t uneven = 0) {
    static int32_t tasks;
    test::start();
    test::frame();
    tasks = 0;
    Scheduler::every({.frames = 30}, [] { tasks++; });
    Measured pace;
    const uint32_t before = tickNumber();
    const auto count = static_cast<int32_t>(10'000'000 / frame);
    for (int32_t i = 0; i < count; i++) {
        test::game.clock += static_cast<uint64_t>(frame + (i % 2 == 0 ? uneven : -uneven));
        test::frame();
        pace.seconds += isTick(30) ? 1 : 0;
    }
    pace.ticks = tickNumber() - before;
    pace.tasks = tasks;
    return pace;
}

bool isAbout(int64_t value, int64_t wanted, int64_t off) {
    return value >= wanted - off && value <= wanted + off;
}

} // namespace

/* What the menu waits for, or does again and again, must not go twice as fast at 60 FPS. */
TEST(ticksKeepTheirPaceAtAnyFrameRate) {
    constexpr int64_t frames[] = {33'367, 33'333, 25'000, 22'222, 20'000, 16'683, 16'667, 8'333};
    for (const int64_t frame : frames) {
        const Measured pace = tenSeconds(frame);
        CHECK(isAbout(pace.ticks, 300, 3));
        CHECK(isAbout(pace.seconds, 10, 1));
        CHECK(isAbout(pace.tasks, 10, 1));
    }
    CHECK_EQUAL(tenSeconds(33'367).ticks, 299U); /* every frame, as there are no more */
    CHECK_EQUAL(tenSeconds(33'367, 4'000).ticks, 299U);
    CHECK_EQUAL(tenSeconds(50'000).ticks, 200U);
    CHECK(isAbout(tenSeconds(16'683, 3'000).ticks, 300, 3));
}

/* 1 is the next frame at any frame rate. */
TEST(aTaskForTheNextFrameDoesNotWaitForATick) {
    static int32_t runs;
    runs = 0;
    test::start();
    test::frame();
    Scheduler::every({.frames = 1}, [] { runs++; });
    for (int32_t i = 0; i < 20; i++) {
        test::game.clock += 16'683;
        test::frame();
    }
    CHECK(isAbout(runs, 20, 1));
}

TEST(aHeldDirectionScrollsAtTheSameSpeedAtSixty) {
    const auto rowsPassed = [](int64_t frame) {
        test::start();
        test::openMenu();
        int32_t moves = 0;
        const Item *last = selectedItem();
        for (int64_t time = 0; time < 1'500'000; time += frame) {
            test::game.clock += static_cast<uint64_t>(frame);
            test::frame(buttons::padDown);
            moves += selectedItem() != last ? 1 : 0;
            last = selectedItem();
        }
        test::frame();
        return moves;
    };
    const int32_t normal = rowsPassed(33'333);
    CHECK(normal > 5);
    CHECK(isAbout(rowsPassed(16'667), normal, 1));
}
