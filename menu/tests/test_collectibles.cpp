#include "check.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"
#include "teleport/collectibles.hpp"

#include "common/map_mark.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <deque>
#include <vector>

/* The collectible finder, and marking them as found. */

using namespace ol;

namespace {

using AddMark = test::Recorded<menu::natives::mapMarkAdd>;
using MoveMark = test::Recorded<menu::natives::mapMarkMove>;

int32_t marksRemoved;

/* The game's own table of finds, with one bucket for a few records each. */
struct State {
    const void *const *functions;
    uint8_t unknown[0x18];
    uint8_t status;
    uint8_t unknown2[7];
};

struct Node {
    uint32_t record;
    uint32_t unknown;
    State *state;
    Node *next;
};

struct Manager {
    uint8_t unknown[0x48];
    Node **buckets;
    uint32_t count;
};

static_assert(offsetof(State, status) == 0x20, "finds must match the game");
static_assert(offsetof(Manager, buckets) == 0x48, "finds must match the game");
static_assert(offsetof(Manager, count) == 0x50, "finds must match the game");

constexpr uint32_t bucketCount = 257;
constexpr int32_t markFunction = 16;

std::deque<State> states;
std::deque<Node> nodes;
Node *buckets[bucketCount];
Manager manager;
Manager *managerPointer;
const void *functions[markFunction + 1];
int32_t marks;

void markFound(uintptr_t state, uint32_t amount, uint32_t shows) {
    CHECK_EQUAL(amount, 1U);
    CHECK_EQUAL(shows, 0U);
    marks++;
    reinterpret_cast<State *>(state)->status |= 1;
}

void markCounted(uintptr_t /*state*/, uint32_t /*amount*/, uint32_t /*shows*/) {}

/* Several places can belong to one record. */
void add(uint32_t record) {
    for (const Node *node = buckets[record % bucketCount]; node; node = node->next) {
        if (node->record == record) {
            return;
        }
    }
    states.push_back({.functions = functions, .unknown = {}, .status = 0, .unknown2 = {}});
    Node *&first = buckets[record % bucketCount];
    nodes.push_back({.record = record, .unknown = 0, .state = &states.back(), .next = first});
    first = &nodes.back();
}

State &stateOf(uint32_t record) {
    Node *node = buckets[record % bucketCount];
    while (node->record != record) {
        node = node->next;
    }
    return *node->state;
}

const CollectibleSpot &spot(int32_t kind, int32_t place) {
    return collectibleKinds[kind].spots[place];
}

void start(const char *settings = "") {
    test::start(settings);
    states.clear();
    nodes.clear();
    std::memset(buckets, 0, sizeof buckets);
    marks = 0;
    for (const CollectibleKind &kind : collectibleKinds) {
        for (const CollectibleSpot &one : kind.spots) {
            add(one.record);
        }
        for (const uint32_t record : kind.others) {
            add(record);
        }
    }
    functions[markFunction] = reinterpret_cast<const void *>(markFound);
    manager = {.unknown = {}, .buckets = buckets, .count = bucketCount};
    managerPointer = &manager;
    test::put(menu::addresses::discoverables, &managerPointer);
    test::put(menu::addresses::findMark, markFound);
    test::put(menu::addresses::findMarkCounted, markCounted);
    AddMark::use();
    AddMark::result = 7;
    MoveMark::use();
    MoveMark::result = 1;
    marksRemoved = 0;
    test::put(menu::addresses::mapMarkRemove, +[](int32_t /*kind*/, uint32_t /*mark*/) { marksRemoved++; });
    test::putRest(needs<findMarkNeeds, mapMarkNeeds, Player::teleportNeeds>);
    test::openMenu();
    CHECK(test::choose("Teleport Menu"));
    CHECK(test::choose("Collectibles"));
}

int32_t found() {
    int32_t all = 0;
    for (const State &state : states) {
        all += state.status & 1;
    }
    return all;
}

} // namespace

TEST(marksOneKindOnlyAfterAskingTwice) {
    start();
    CHECK(test::select("Which ones"));
    test::press(buttons::padRight); /* Collectible cards */
    CHECK(test::choose("Mark all of these as found"));
    test::frames(60);
    CHECK_EQUAL(marks, 0);
    CHECK(test::game.help.find("cannot be undone") != std::string::npos);
    CHECK(test::choose("Mark all of these as found"));
    test::frames(600);
    const CollectibleKind &cards = collectibleKinds[0];
    CHECK(marks > 0);
    CHECK_EQUAL(marks, found());
    for (const CollectibleSpot &one : cards.spots) {
        CHECK(finds::isFound(one.record));
    }
    CHECK(!finds::isFound(spot(1, 0).record));
    CHECK(test::game.help.find("Marked as found") != std::string::npos);
    CHECK(test::select("Which ones"));
    test::press(buttons::padLeft); /* the menu keeps the choice until it starts again */
}

TEST(marksEveryRecordOnce) {
    start();
    CHECK(test::choose("Mark all of these as found"));
    CHECK(test::choose("Mark all of these as found"));
    test::frames(60);
    CHECK(marks > 0);
    CHECK(marks < static_cast<int32_t>(states.size())); /* a few in each frame */
    test::frames(2000);
    CHECK_EQUAL(marks, found());
    CHECK_EQUAL(found(), static_cast<int32_t>(states.size()));
}

TEST(neverCallsAFunctionThatItDoesNotKnow) {
    start();
    static int32_t wrongCalls;
    wrongCalls = 0;
    functions[markFunction] = reinterpret_cast<const void *>(+[](uintptr_t, uint32_t, uint32_t) { wrongCalls++; });
    CHECK(test::choose("Mark all of these as found"));
    CHECK(test::choose("Mark all of these as found"));
    test::frames(2000);
    CHECK_EQUAL(wrongCalls, 0);
    CHECK_EQUAL(found(), 0);
}

TEST(doesNothingWithoutASave) {
    start();
    managerPointer = nullptr;
    CHECK(test::choose("Mark all of these as found"));
    CHECK(test::choose("Mark all of these as found"));
    test::frames(60);
    CHECK_EQUAL(marks, 0);
    CHECK(test::game.help.find("save is loaded") != std::string::npos);
}

TEST(showsTheNearestMissingOne) {
    start();
    CHECK(test::choose("Show the nearest missing one"));
    test::frames(3);
    const auto nearest = [] {
        const CollectibleSpot *best = nullptr;
        float least = 0.0F;
        for (const CollectibleKind &kind : collectibleKinds) {
            for (const CollectibleSpot &one : kind.spots) {
                const Vec3 way = {.x = one.x - fake::playerPosition.x, .y = one.y - fake::playerPosition.y};
                if ((stateOf(one.record).status & 1) == 0 && (!best || way.length() < least)) {
                    best = &one;
                    least = way.length();
                }
            }
        }
        return best;
    };
    const CollectibleSpot *const first = nearest();
    CHECK_EQUAL(AddMark::count, 1);
    CHECK_EQUAL(AddMark::argument<Vec3>(1).x, first->x);
    CHECK_EQUAL(AddMark::argument<Vec3>(1).y, first->y);
    stateOf(first->record).status = 1; /* the player picks it up */
    test::frames(60);
    const CollectibleSpot *const second = nearest();
    CHECK(second->record != first->record);
    CHECK_EQUAL(MoveMark::argument<Vec3>(1).x, second->x);
    CHECK_EQUAL(MoveMark::argument<Vec3>(1).y, second->y);
    CHECK(test::choose("Show the nearest missing one"));
    test::frames(2);
    CHECK_EQUAL(marksRemoved, 1);
}
