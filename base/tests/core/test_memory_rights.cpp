#include "check.hpp"
#include "game.hpp"
#include "ol/memory.hpp"

/* Whether memory is there, and may be written. */

using namespace ol;

namespace {

uintptr_t addressOf(const void *place) {
    return reinterpret_cast<uintptr_t>(place);
}

} // namespace

TEST(knowsWhichMemoryIsThere) {
    test::start();
    static uint8_t some[0x9000];
    constexpr uintptr_t nowhere = 0x7000'1234'5000;
    CHECK(memory::isMapped(addressOf(some), sizeof some));
    CHECK(memory::isMapped(addressOf(some), sizeof some, memory::MemoryUse::Write));
    CHECK(!memory::isMapped(nowhere, 8));
    CHECK(!memory::isMapped(0, 8));
    CHECK(!memory::isMapped(~uintptr_t{0} - 4, 8)); /* past the end of everything */
}

TEST(knowsMemoryThatMayOnlyBeRead) {
    test::start();
    static uint8_t some[16];
    test::game.hasReadOnlyMemory = true;
    CHECK(memory::isMapped(addressOf(some), sizeof some));
    CHECK(!memory::isMapped(addressOf(some), sizeof some, memory::MemoryUse::Write));
}

TEST(doesNotGuessWhenTheConsoleCannotTell) {
    test::start();
    static uint8_t some[16];
    test::game.host.memoryRights = nullptr;
    CHECK(!memory::isMapped(addressOf(some), sizeof some));
}
