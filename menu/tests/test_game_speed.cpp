#include "check.hpp"
#include "fake_lan.hpp"

#include "common/slow_motion.hpp"
#include "online/cars.hpp"
#include "online/players.hpp"

#include <algorithm>
#include <iterator>

/* The weapon wheel slows the game down, which must not happen in a game with others. */

using namespace ol;

/* The start of this program, as of the game. */
extern "C" const char __executable_start;

namespace {

using Lan = FakeLan;

constexpr float wheelSpeed = 0.2F;

/* The numbers of a game that keeps one speed for scripts and others beside it, and runs at the slowest of them. */
class SpeedGame {
  public:
    static constexpr int32_t middle = 0x3000;
    static constexpr int32_t script = middle + 0x400;
    static constexpr int32_t wheel = script + 3;
    static constexpr int32_t ability = script - 5;
    static constexpr int32_t other = script + 7; /* always 1, and no speed */
    static constexpr int32_t constant = middle - 0x100;
    static constexpr int32_t farAway = script + 0x900; /* slows down too, and is not beside the others */
    static constexpr int32_t copy = script - 0x900;    /* the same number, but not at the normal speed */

    static void use() {
        test::start();
        Lan::use();
        test::putRest(needs<lan::puppetNeeds, lan::carNeeds, Vehicle::seatNeeds>);
        test::game.host.imageBase = reinterpret_cast<uintptr_t>(&__executable_start);
        std::ranges::fill(numbers, 0.0F);
        for (const int32_t one : {script, wheel, ability, other, farAway}) {
            numbers[one] = 1.0F;
        }
        numbers[middle] = 1.0F / 60.0F;
        numbers[constant] = 0.9971F; /* looks like what is asked for, but never changes */
        writesAlways = false;
        test::game.host.memoryRights = findRights;
        test::put(menu::addresses::frameShortest, &numbers[middle]);
        test::put(menu::natives::timeScale, +[](NativeContext *context) { numbers[script] = context->args[0].f; });
        test::put(natives::frameTime, +[](NativeContext *context) { context->result[0].f = Lan::step * speed(); });
        slowMotion::choice = 0;
    }

    static void stop() {
        Lan::end(XL_LEFT);
        Lan::frames(3);
        slowMotion::choice = 0;
        test::game.host.imageBase = 0;
    }

    static float speed() { return std::min({numbers[script], numbers[wheel], numbers[ability], numbers[farAway]}); }

    /* How the game writes its own number: once when the wheel opens, or again and again. */
    static void openWheel(bool isOpen, int32_t which = wheel) {
        open = isOpen ? which : 0;
        numbers[which] = isOpen ? wheelSpeed : 1.0F;
        numbers[copy] = isOpen ? wheelSpeed : 0.5F;
    }

    /* Returns in how many of the frames the game was slower than that. */
    static int32_t slowFrames(int32_t count, float than) {
        int32_t slow = 0;
        for (int32_t i = 0; i < count; i++) {
            if (writesAlways && open != 0) {
                numbers[open] = wheelSpeed;
            }
            Lan::frame();
            slow += speed() < than ? 1 : 0;
        }
        return slow;
    }

    static inline bool writesAlways;
    static inline float numbers[0x6000];

  private:
    /* Nothing else of this program is part of the game. */
    static int32_t findRights(const void *address, void **start, void **end, uint32_t *rights) {
        constexpr uint32_t readAndWrite = 3;
        *start = static_cast<void *>(std::begin(numbers));
        *end = static_cast<void *>(std::end(numbers));
        *rights = readAndWrite;
        return address >= *start && address < *end ? 0 : -1;
    }

    static inline int32_t open;
};

/* Long enough to find the numbers, whether or not it was done before. */
constexpr int32_t enough = 400;
constexpr float almost = 0.99F;

} // namespace

TEST(theWeaponWheelSlowsNobodyDownTogether) {
    SpeedGame::use();
    Lan::frames(10);

    /* Alone it is as the game wants it. */
    SpeedGame::openWheel(true);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 60);
    SpeedGame::openWheel(false);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 0);

    Lan::join();
    CHECK_EQUAL(SpeedGame::slowFrames(enough, almost), 0); /* nobody can notice the search */
    CHECK_EQUAL(SpeedGame::speed(), 1.0F);

    for (const bool isAlways : {false, true}) {
        SpeedGame::writesAlways = isAlways;
        SpeedGame::openWheel(true);
        CHECK(SpeedGame::slowFrames(10, almost) < 5);
        CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 0);
        SpeedGame::openWheel(false);
        CHECK_EQUAL(SpeedGame::slowFrames(30, almost), 0);
    }
    /* It is known by now. */
    SpeedGame::openWheel(true);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 0);
    SpeedGame::openWheel(false);

    /* Something else that slows down, with a number of its own. */
    SpeedGame::openWheel(true, SpeedGame::ability);
    CHECK(SpeedGame::slowFrames(10, almost) < 5);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 0);
    SpeedGame::openWheel(false, SpeedGame::ability);
    CHECK_EQUAL(SpeedGame::numbers[SpeedGame::constant], 0.9971F);
    CHECK_EQUAL(SpeedGame::numbers[SpeedGame::other], 1.0F);
    CHECK_EQUAL(SpeedGame::numbers[SpeedGame::middle], 1.0F / 60.0F);

    /* After the game with others, all of it is back. */
    Lan::end(XL_LEFT);
    Lan::frames(3);
    SpeedGame::openWheel(true);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 60);
    SpeedGame::openWheel(false);

    /* The next time it does not have to look again. */
    Lan::join();
    Lan::frames(3);
    SpeedGame::openWheel(true);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 0);
    SpeedGame::openWheel(false);
    SpeedGame::stop();
}

/* The number is somewhere else in the game: then it takes until the third time. */
TEST(whatSlowsTheGameDownIsFoundAnywhere) {
    SpeedGame::use();
    Lan::join();
    Lan::frames(enough);
    for (int32_t i = 0; i < 2; i++) {
        SpeedGame::openWheel(true, SpeedGame::farAway);
        CHECK(SpeedGame::slowFrames(150, almost) < (i == 0 ? 151 : 40));
        SpeedGame::openWheel(false, SpeedGame::farAway);
        CHECK_EQUAL(SpeedGame::slowFrames(40, almost), 0);
    }
    SpeedGame::openWheel(true, SpeedGame::farAway);
    CHECK_EQUAL(SpeedGame::slowFrames(60, almost), 0);
    CHECK_EQUAL(SpeedGame::numbers[SpeedGame::copy], wheelSpeed);
    SpeedGame::openWheel(false, SpeedGame::farAway);
    SpeedGame::stop();
}

TEST(onlyTheHostSlowsAGameWithOthersDown) {
    SpeedGame::use();
    slowMotion::choice = 2;
    Lan::frames(3);
    CHECK_EQUAL(SpeedGame::speed(), 0.5F);

    /* Nobody has slow motion of their own there. */
    Lan::join();
    Lan::frames(3);
    CHECK_EQUAL(SpeedGame::speed(), 1.0F);
    Lan::status.rules[XL_RULE_SPEED] = 60;
    Lan::frames(enough);
    CHECK_EQUAL(SpeedGame::speed(), 0.6F);
    SpeedGame::openWheel(true);
    CHECK(SpeedGame::slowFrames(10, 0.59F) < 5);
    CHECK_EQUAL(SpeedGame::slowFrames(60, 0.59F), 0);
    SpeedGame::openWheel(false);
    Lan::status.rules[XL_RULE_SPEED] = 100;
    Lan::frames(3);
    CHECK_EQUAL(SpeedGame::speed(), 1.0F);

    Lan::end(XL_LEFT);
    Lan::frames(3);
    CHECK_EQUAL(SpeedGame::speed(), 0.5F);
    slowMotion::choice = 0;
    Lan::frames(3);
    CHECK_EQUAL(SpeedGame::speed(), 1.0F);
    SpeedGame::stop();
}
