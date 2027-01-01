#include "check.hpp"

#include "ol_loader/model_checks.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

using namespace ol;
using namespace ol::loader;

namespace {

constexpr uint8_t usualStart[] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57};

/* A game whose code is an array here. */
struct Game1 {
    static constexpr uint64_t place = 0x100; /* of each function */

    std::vector<uint8_t> code = std::vector<uint8_t>(0x2000, 0x90);
    std::vector<uint8_t> table = std::vector<uint8_t>(0x418);
    const void *object = table.data();
    const void *pointer = &object;
    std::unique_ptr<Build> build = std::make_unique<Build>();
    int32_t next = 1;

    [[nodiscard]] uint64_t base() const { return reinterpret_cast<uint64_t>(code.data()); }

    uint64_t addFunction() {
        const uint64_t at = place * static_cast<uint64_t>(next++);
        std::copy(std::begin(usualStart), std::end(usualStart), code.begin() + static_cast<ptrdiff_t>(at));
        return at;
    }

    void put(OffsetId id, uint64_t value) const { build->value[id.index] = value; }

    void putSlot(uint32_t slot, uint64_t address) { std::memcpy(table.data() + slot, &address, sizeof address); }

    Game1() {
        for (const OffsetId id :
             {OffsetId(addresses::rawFilesAdd), OffsetId(addresses::rawFilesOrder), OffsetId(addresses::streamCanDrop),
              OffsetId(addresses::streamDrop), OffsetId(addresses::fileDevice), OffsetId(addresses::diskRead)}) {
            put(id, addFunction());
        }
        for (const uint32_t slot : {0x2a8U, 0x2b0U, 0x2b8U}) {
            putSlot(slot, base() + addFunction());
        }
        put(addresses::codeEnd, code.size());
        put(addresses::rawFiles, reinterpret_cast<uint64_t>(&pointer) - base());
    }

    [[nodiscard]] const char *check() const {
        return checkModelFunctions({.process = Process(1), .title = "", .build = build.get(), .base = base()});
    }
};

} // namespace

TEST(functionsStartLikeThis) {
    const std::array<uint8_t, 16> usual = {0x55, 0x48, 0x89, 0xe5};
    const std::array<uint8_t, 16> other = {0x48, 0x83, 0xec, 0x18};
    const std::array<uint8_t, 16> nothing = {};
    const std::array<uint8_t, 4> middle = {0x48, 0x8b, 0x07, 0x85};
    const std::array<uint8_t, 4> afterReturn = {0x5d, 0xc3, 0x90, 0x90};
    const std::array<uint8_t, 4> afterReturnAtOnce = {0x41, 0x5f, 0x5d, 0xc3};
    CHECK(isFunctionStart(middle, usual));
    CHECK(!isFunctionStart(middle, other));
    CHECK(isFunctionStart(afterReturn, other));
    CHECK(isFunctionStart(afterReturnAtOnce, other));
    CHECK(!isFunctionStart(afterReturn, nothing));
}

TEST(theFunctionsOfTheGameAreChecked) {
    const Game1 game;
    CHECK(game.check() == nullptr);

    Game1 middle;
    middle.put(addresses::streamDrop, Game1::place + 2);
    CHECK(middle.check() != nullptr);

    Game1 outside;
    outside.put(addresses::streamDrop, outside.code.size() + 0x100);
    CHECK(outside.check() != nullptr);

    Game1 wrongSlot;
    wrongSlot.putSlot(0x2b0, wrongSlot.base() + Game1::place + 2);
    CHECK(wrongSlot.check() != nullptr);

    Game1 emptySlot;
    emptySlot.putSlot(0x2b8, 0);
    CHECK(emptySlot.check() != nullptr);

    Game1 noObject;
    noObject.pointer = nullptr;
    CHECK(noObject.check() != nullptr);

    Game1 unknown;
    unknown.put(addresses::diskRead, unknownOffset);
    CHECK_EQUAL(unknown.check(), "This version of the game is not known well enough for it");
}
