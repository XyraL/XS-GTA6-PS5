#include "check.hpp"
#include "fake_process.hpp"

#include "ol_loader/frame_calls.hpp"
#include "ol_loader/inject.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>

#include <sys/mman.h>

using namespace ol;
using namespace ol::loader;

namespace {

/* A game of one of the supported versions. Most hide their code: reading that ends the test. */
class HiddenGame {
  public:
    static constexpr uint64_t systemRoutine = 0x900001230;

    explicit HiddenGame(const Build &build, bool showsCode = false)
        : image_(mmap(usualPlace, size + room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1,
                      0)) {
        constexpr int runnable = 4;
        const auto base = reinterpret_cast<uint64_t>(image_);
        const uint64_t code = remote::wholePages(build.entry(addresses::codeEnd.index, base) - base);
        mprotect(image_, code, showsCode ? PROT_READ | PROT_WRITE : PROT_NONE);
        fakeProcess = {.memory = {{base, base + code, showsCode ? PROT_READ | PROT_WRITE : runnable},
                                  {base + code, base + size, PROT_READ | PROT_WRITE}},
                       .title = build.titleIds[0],
                       .version = build.version,
                       .base = base,
                       .canPatch = showsCode};
        game_ = {.process = Process(1), .title = build.titleIds[0], .build = &build, .base = base};
        put(addresses::acquireSlot, game_.address(addresses::acquireRoutine));
        put(addresses::scriptSlot, game_.address(addresses::scriptRoutine));
        put(addresses::imageSlot, game_.address(addresses::imageRoutine));
        put(addresses::soundSlot, game_.address(addresses::soundRoutine));
        put(addresses::padSlot, systemRoutine);
        for (const AddressId place : showsCode ? std::span(calls) : std::span<const AddressId>()) {
            putCall(place, game_.address(addresses::lockAcquire));
        }
    }
    ~HiddenGame() { munmap(image_, size + room); }
    HiddenGame(const HiddenGame &) = delete;
    HiddenGame &operator=(const HiddenGame &) = delete;

    [[nodiscard]] const Game &game() const { return game_; }
    [[nodiscard]] uint64_t get(AddressId slot) const { return *at(slot); }
    void put(AddressId slot, uint64_t routine) const { *at(slot) = routine; }

    [[nodiscard]] uint64_t end() const { return game_.base + size; }

    /* The two that give the frames. */
    static constexpr std::array calls = {addresses::frameHook, addresses::secondFrameHook};
    void putCall(AddressId place, uint64_t target) const {
        const CallCode code = encodeCall(game_.address(place), target);
        std::memcpy(reinterpret_cast<void *>(game_.address(place)), code.data(), code.size());
    }
    [[nodiscard]] std::optional<uint64_t> targetOf(AddressId place) const {
        CallCode code;
        std::memcpy(code.data(), reinterpret_cast<const void *>(game_.address(place)), code.size());
        return targetOfCall(code, game_.address(place));
    }

  private:
    static constexpr size_t size = 0x10000000;
    static constexpr size_t room = 0x10000; /* after it, where menus go */
    static inline void *const usualPlace = reinterpret_cast<void *>(0x60000000);

    [[nodiscard]] uint64_t *at(AddressId slot) const { return reinterpret_cast<uint64_t *>(game_.address(slot)); }

    void *image_;
    Game game_;
};

constexpr std::array slots = {addresses::acquireSlot, addresses::imageSlot, addresses::soundSlot, addresses::padSlot,
                              addresses::scriptSlot};

using Trampolines = std::array<uint8_t, LoadedCore::trampolinesSize>;

LoadedCore coreWith(Trampolines &trampolines) {
    return {.trampolines = reinterpret_cast<uint64_t>(trampolines.data()),
            .codeHooks = 0,
            .shared = 0,
            .tick = 1,
            .pad = 2,
            .render = 4,
            .image = 5,
            .sound = 6,
            .codeSize = remote::pageSize};
}

} // namespace

TEST(knowsEachVersionWithoutItsCode) {
    for (const Build &build : builds) {
        const HiddenGame hidden(build);
        CHECK(checkGame().state == GameState::Ready);
        fakeProcess.version.clear(); /* then the size of the code has to tell */
        const GameCheck guessed = checkGame();
        CHECK(guessed.state == GameState::Ready);
        CHECK(guessed.game.build == &build);
    }
}

TEST(waitsUntilTheSlotsAreFilled) {
    const HiddenGame hidden(builds[0]);
    hidden.put(addresses::padSlot, hidden.game().address(addresses::padStub) + sizeof(ImportStub));
    CHECK(checkGame().state == GameState::NotReady);
    hidden.put(addresses::padSlot, HiddenGame::systemRoutine);
    CHECK(checkGame().state == GameState::Ready);
    hidden.put(addresses::imageSlot, 0);
    CHECK(checkGame().state == GameState::NotReady);
}

TEST(refusesAnotherVersion) {
    const HiddenGame hidden(builds[0]);
    hidden.put(addresses::soundSlot, hidden.game().address(addresses::imageRoutine));
    CHECK(checkGame().state == GameState::NotReady);
    hidden.put(addresses::soundSlot, HiddenGame::systemRoutine); /* of another tool */
    CHECK(checkGame().state == GameState::Ready);
    fakeProcess.memory[0].end += remote::pageSize;
    CHECK(checkGame().state == GameState::NotReady);
}

TEST(hooksTheDataAndNoCode) {
    const HiddenGame hidden(builds[0]);
    const auto trampolines = std::make_unique<Trampolines>();
    const LoadedCore core = coreWith(*trampolines);
    CHECK(installDataHooks(hidden.game(), core));
    for (const AddressId slot : slots) {
        CHECK(hidden.get(slot) >= core.trampolines && hidden.get(slot) < core.trampolines + trampolines->size());
    }
}

TEST(aHookThatFailsTakesTheOthersWithIt) {
    for (int failing = 1; failing <= static_cast<int>(slots.size()); failing++) {
        const HiddenGame hidden(builds[0]);
        std::array<uint64_t, slots.size()> before = {};
        std::ranges::transform(slots, before.begin(), [&](AddressId slot) { return hidden.get(slot); });
        const auto trampolines = std::make_unique<Trampolines>();
        fakeProcess.failingSlotWrite = failing;
        CHECK(!installDataHooks(hidden.game(), coreWith(*trampolines)));
        for (size_t i = 0; i < slots.size(); i++) {
            CHECK_EQUAL(hidden.get(slots[i]), before[i]);
        }
    }
}

namespace {

/* After the game and within reach of its code, as the real ones are. */
LoadedCore coreNear(const HiddenGame &game) {
    LoadedCore core = {};
    core.trampolines = game.end();
    core.tick = 1;
    core.pad = 2;
    core.render = 4;
    core.image = 5;
    core.sound = 6;
    return core;
}

bool isIn(const LoadedCore &core, uint64_t address) {
    return address >= core.trampolines && address < core.trampolines + LoadedCore::trampolinesSize;
}

/* What the stub did, or zeros when there was none. */
struct StubRun {
    uint64_t wentOnTo = 0;
    uint64_t place = 0;
};

/* Runs it as the game does: it opens the memory, and goes on to where the call went before. */
StubRun runOn(const HiddenGame &game, const SharedMemory &memory, FramesFrom frames) {
    StubRun run;
    fakeProcess.onPatch = [&](uint64_t address) {
        for (const AddressId call : HiddenGame::calls) {
            const uint64_t stub = game.targetOf(call).value_or(0);
            if (address != game.game().address(call) || stub < game.game().address(addresses::codeEnd) ||
                stub >= game.game().address(addresses::codeEnd) + remote::wholePages(1)) {
                continue;
            }
            const auto *const code = reinterpret_cast<const uint8_t *>(stub);
            constexpr std::array<uint8_t, 2> toRdi = {0x48, 0xbf};
            constexpr std::array<uint8_t, 2> toRax = {0x48, 0xb8};
            constexpr std::array<uint8_t, 2> jump = {0xff, 0xe0};
            const auto *const end = code + 0x80;
            const auto *const placeAt = std::search(code, end, toRdi.begin(), toRdi.end());
            const auto *const jumpAt = std::search(code, end, jump.begin(), jump.end());
            CHECK(placeAt != end && jumpAt != end && std::equal(toRax.begin(), toRax.end(), jumpAt - 10));
            std::memcpy(&run.place, placeAt + 2, sizeof run.place);
            std::memcpy(&run.wentOnTo, jumpAt - 8, sizeof run.wentOnTo);
            std::memcpy(memory.bytes().data(), &run.place, sizeof run.place);
        }
    };
    const std::optional<uint64_t> place = mapNearCode(game.game(), memory, frames);
    fakeProcess.onPatch = nullptr;
    CHECK_EQUAL(place.value_or(0), run.place);
    return run;
}

} // namespace

TEST(theGameOpensTheMemoryInACallOfItsOwn) {
    const HiddenGame game(builds[0], true);
    const uint64_t lock = game.game().address(addresses::lockAcquire);
    for (const FramesFrom frames : {FramesFrom::Calls, FramesFrom::Scripts}) {
        const auto memory = SharedMemory::create(0x8000);
        CHECK(memory.has_value());
        const StubRun run = runOn(game, *memory, frames);
        CHECK(run.place != 0);
        CHECK_EQUAL(run.wentOnTo, lock);
        CHECK_EQUAL(game.targetOf(addresses::frameHook).value_or(0), lock); /* as it was */
    }
}

/* The other menu was there first, so the calls that give the frames are not those of the game any more. */
TEST(opensTheMemoryBesideAnotherMenu) {
    const HiddenGame game(builds[0], true);
    const uint64_t ofAnotherMenu = game.game().address(addresses::codeEnd) + 0x200000;
    for (const AddressId call : HiddenGame::calls) {
        game.putCall(call, ofAnotherMenu);
    }
    const auto memory = SharedMemory::create(0x8000);
    CHECK(memory.has_value());
    CHECK_EQUAL(runOn(game, *memory, FramesFrom::Calls).place, 0U); /* a whole menu stays out */
    const StubRun run = runOn(game, *memory, FramesFrom::Scripts);
    CHECK(run.place != 0);
    CHECK_EQUAL(run.wentOnTo, ofAnotherMenu);
    CHECK_EQUAL(game.targetOf(addresses::frameHook).value_or(0), ofAnotherMenu);

    /* One of them may be no call at all. */
    *reinterpret_cast<uint8_t *>(game.game().address(addresses::frameHook)) = 0xe9;
    std::ranges::fill(memory->bytes().first(8), uint8_t{0});
    CHECK_EQUAL(runOn(game, *memory, FramesFrom::Scripts).wentOnTo, ofAnotherMenu);
}

TEST(takesTheFramesFromTheScriptsBesideAnotherMenu) {
    const HiddenGame game(builds[0], true);
    const uint64_t ofAnotherMenu = game.game().address(addresses::codeEnd) + 0x200000;
    for (const AddressId call : HiddenGame::calls) {
        game.putCall(call, ofAnotherMenu);
    }
    game.put(addresses::acquireSlot, HiddenGame::systemRoutine);
    const uint64_t script = game.get(addresses::scriptSlot);
    const LoadedCore core = coreNear(game);
    CHECK(!installHooks(game.game(), core, FramesFrom::Calls)); /* two whole menus do not go together */
    CHECK_EQUAL(game.get(addresses::scriptSlot), script);
    CHECK_EQUAL(game.get(addresses::acquireSlot), HiddenGame::systemRoutine);
    CHECK(installHooks(game.game(), core, FramesFrom::Scripts));
    CHECK(std::ranges::all_of(slots, [&](AddressId slot) { return isIn(core, game.get(slot)); }));
    CHECK_EQUAL(game.targetOf(addresses::frameHook).value_or(0), ofAnotherMenu);
}

/* A whole menu that comes later needs the calls as the game has them. */
TEST(leavesTheCallsToTheMenuThatComesLater) {
    const HiddenGame game(builds[0], true);
    LoadedCore small = coreNear(game);
    small.trampolines += 0x1000;
    CHECK(installHooks(game.game(), small, FramesFrom::Scripts));
    const uint64_t script = game.get(addresses::scriptSlot);
    const LoadedCore core = coreNear(game);
    CHECK(installHooks(game.game(), core, FramesFrom::Calls));
    for (const AddressId call : HiddenGame::calls) {
        CHECK(isIn(core, game.targetOf(call).value_or(0)));
    }
    CHECK_EQUAL(game.get(addresses::scriptSlot), script);
    CHECK(isIn(core, game.get(addresses::padSlot)));
}

namespace {

/* After the game, as far as the room there goes. */
MemoryRange putMenuWithText(const HiddenGame &game, std::string_view text) {
    constexpr size_t size = 0x8000;
    std::ranges::copy(text, reinterpret_cast<char *>(game.end()) + 0x4321);
    const MemoryRange memory = {.start = game.end(), .end = game.end() + size, .protection = PROT_READ | PROT_WRITE};
    fakeProcess.memory.push_back(memory);
    return memory;
}

} // namespace

TEST(knowsWhoHasTheCalls) {
    for (const Build &build : builds) {
        const HiddenGame game(build, true);
        CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::Game);

        game.putCall(addresses::secondFrameHook, game.end() + 0x100); /* nobody knows what is there */
        CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::AnotherProgram);

        putMenuWithText(game, "x/data/ /data/other/music");
        CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::AnotherProgram);
    }
}

TEST(doesNotGoIntoTheGameASecondTime) {
    const HiddenGame game(builds[0], true);
    for (const AddressId call : HiddenGame::calls) {
        game.putCall(call, game.end() + 0x100);
    }
    putMenuWithText(game, "/data/other/data/mine/scripts");
    CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::ThisMenu);
    CHECK(whoHasTheCalls(game.game(), "/data/min") == CallsOf::AnotherProgram); /* not only the start of a name */

    *reinterpret_cast<uint8_t *>(game.game().address(addresses::frameHook)) = 0xe9; /* a jump goes there as well */
    CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::ThisMenu);
}

/* As in a copy of the game that somebody changed. */
TEST(otherCodeInTheGameIsNotItsOwnCall) {
    for (const AddressId call : HiddenGame::calls) {
        const HiddenGame game(builds[0], true);
        *reinterpret_cast<uint8_t *>(game.game().address(call)) = 0x90;
        CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::AnotherProgram);
        const auto memory = SharedMemory::create(0x8000);
        CHECK(memory.has_value());
        CHECK(runOn(game, *memory, FramesFrom::Scripts).place != 0);
        CHECK(installHooks(game.game(), coreNear(game), FramesFrom::Scripts));
        CHECK_EQUAL(*reinterpret_cast<const uint8_t *>(game.game().address(call)), 0x90U);
    }
    const HiddenGame game(builds[0], true);
    game.putCall(addresses::frameHook, game.game().address(addresses::acquireRoutine)); /* inside the game */
    CHECK(whoHasTheCalls(game.game(), "/data/mine") == CallsOf::AnotherProgram);
}

TEST(staysOutWhenTheScriptsAreNotThoseOfTheGame) {
    const HiddenGame hidden(builds[0]);
    fakeProcess.canPatch = true;
    const uint64_t other = hidden.game().address(addresses::imageRoutine);
    hidden.put(addresses::scriptSlot, other);
    const auto trampolines = std::make_unique<Trampolines>();
    CHECK(!installHooks(hidden.game(), coreWith(*trampolines), FramesFrom::Scripts));
    CHECK_EQUAL(hidden.get(addresses::scriptSlot), other);
    CHECK_EQUAL(hidden.get(addresses::padSlot), HiddenGame::systemRoutine);
}
