#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"

#include "misc/graphics.hpp"
#include "ol/ol.hpp"
#include "settings/game_tab.hpp"

#include <cstring>
#include <string>

using namespace ol;

namespace {

using State = CodeHookBox::State;

/* What the game keeps about its frame rate and its graphics. */
struct FakeGraphics {
    uint32_t time = 33333;
    uint8_t lock = 2;
    uint8_t lockUsed = 2;
    float shortest = 1.0F / 60.0F;
    float aimed = 1.0F / 30.0F;
    float distance = 1.0F;
    uint8_t rateCode[2][8] = {{0x3d, 0xe8, 0x03, 0x00, 0x00}, {0x3d, 0xe8, 0x03, 0x00, 0x00}};
    uint8_t scaleCode[16] = {0xc5, 0xf8, 0x13, 0x87, 0x90, 0x00, 0x00, 0x00, 0xc3};

    alignas(8) uint8_t manager[0x2300] = {};
    void *holder[2] = {nullptr, static_cast<void *>(manager)};
    void *const holderPointer = static_cast<void *>(holder);

    static constexpr size_t shadows = 0xc64;
    static constexpr size_t reflections = 0xc88;
    static constexpr size_t tracedShadows = 0xd54;
    static constexpr size_t softShadows = 0xd70;
    static constexpr size_t fogLight = 0xda4;
    static constexpr size_t rate = 0xe1c;
    static constexpr size_t copy = 0x6a0;
    static constexpr size_t ask = 0x22f0;

    FakeGraphics() {
        test::put(menu::addresses::frameTime, &time);
        test::put(menu::addresses::frameLock, &lock);
        test::put(menu::addresses::frameLockUsed, &lockUsed);
        test::put(menu::addresses::frameRateChosen, &rateCode[0]);
        test::put(menu::addresses::frameRateForced, &rateCode[1]);
        test::put(menu::addresses::frameShortest, &shortest);
        test::put(menu::addresses::frameAimed, &aimed);
        test::put(menu::addresses::drawDistance, &distance);
        test::put(menu::addresses::pictureScale, &scaleCode);
        test::put(menu::addresses::gameSettings, &holderPointer);
        set(0x800, 2);
        set(0x804, 8);
        setBoth(shadows, 2);
        setBoth(softShadows, 1);
        setBoth(tracedShadows, 0x0101);
        setBoth(reflections, 2);
        setBoth(fogLight, 1);
        setBoth(0xda8, 1);
        setBoth(0xe10, 3840);
        setBoth(0xe14, 2160);
        setBoth(rate, 30);
    }

    void set(size_t place, uint32_t value) { std::memcpy(&manager[place], &value, sizeof value); }
    void setBoth(size_t place, uint32_t value) {
        set(place, value);
        set(place + copy, value);
    }
    [[nodiscard]] uint32_t get(size_t place) const {
        uint32_t value = 0;
        std::memcpy(&value, &manager[place], sizeof value);
        return value;
    }

    /* What the game does once it is asked. */
    bool takeOver() {
        const bool isAsked = manager[ask] != 0;
        if (isAsked) {
            std::memcpy(&manager[0x808], &manager[0x808 + copy], copy);
            manager[ask] = 0;
        }
        return isAsked;
    }
};

/* What a row of the page says. */
std::string told(const char *label) {
    for (const Item &item : graphicsPage.items) {
        if (item.kind() == ItemKind::Info && std::string(item.label()) == label) {
            char text[64];
            TextWriter out(text);
            item.text()(out);
            return out.text();
        }
    }
    return "no such row";
}

} // namespace

TEST(raisesTheFrameRateAndBringsTheOldOneBack) {
    test::start();
    FakeGraphics game;
    test::frames(2);
    CHECK_EQUAL(game.time, 33333U);
    CHECK_EQUAL(game.lock, 2);

    test::start("sixty_fps=1\n");
    test::put(menu::addresses::frameTime, &game.time);
    FakeGraphics again;
    test::frames(2);
    CHECK_EQUAL(again.time, 16667U);
    CHECK_EQUAL(again.lock, 0xff);
    CHECK(again.shortest < 0.001F);
    CHECK(again.aimed < 0.001F);

    /* A loading screen sets it back. */
    again.time = 33333;
    again.lock = 2;
    test::frame();
    CHECK_EQUAL(again.time, 16667U);
    CHECK_EQUAL(again.lock, 0xff);

    again.lock = 1;
    test::openMenu();
    test::choose("Camera & HUD Menu");
    test::choose("Frame Rate & Graphics");
    test::choose("60 FPS");
    test::frame();
    CHECK_EQUAL(again.time, 33333U);
    CHECK_EQUAL(again.lock, 0xff);
    CHECK_EQUAL(again.shortest, 1.0F / 60.0F);
    CHECK_EQUAL(again.aimed, 1.0F / 30.0F);
}

/* The game has its own limit in its settings, and asks for another one in some scenes. */
TEST(raisesTheRateThatTheGameChooses) {
    test::start("sixty_fps=1\n");
    FakeGraphics game;
    game.shortest = 0.0F;
    test::frame();
    CHECK_EQUAL(game.time, 16667U);
    CHECK_EQUAL(told("60 FPS"), "waiting");
    for (int32_t i = 0; i < 2; i++) {
        CodeHookBox::Request &request = test::game.host.shared->codeHooks.requests[i];
        CHECK(request.state == State::Asked);
        CHECK_EQUAL(request.place, reinterpret_cast<uint64_t>(&game.rateCode[i]));
        CHECK_EQUAL(request.codeSize, 5U);
        request.state = State::Installed;
        Registers registers = {};
        registers.rax = 30;
        auto *const routine = reinterpret_cast<CodeHook::Routine *>(request.routine);
        CHECK(routine(registers) == CodeHook::Next::GoOn);
        CHECK_EQUAL(registers.rax, 60U);
    }
    CHECK_EQUAL(told("60 FPS"), "in, used 2 times");
    CHECK(told("Speed").ends_with("limit 60, shown 2x"));

    test::frames(100);
    CHECK_EQUAL(told("Graphics"), "asked the game, try 1");
    CHECK(game.takeOver());
    CHECK_EQUAL(game.get(FakeGraphics::rate), 60U);
    test::frames(100);
    CHECK(!game.takeOver());
    CHECK_EQUAL(told("Graphics"), "in use");

    test::openMenu();
    test::choose("Camera & HUD Menu");
    test::choose("Frame Rate & Graphics");
    test::choose("60 FPS");
    test::frames(100);
    CHECK(game.takeOver());
    CHECK_EQUAL(game.get(FakeGraphics::rate), 30U);
    Registers registers = {};
    registers.rax = 30;
    reinterpret_cast<CodeHook::Routine *>(test::game.host.shared->codeHooks.requests[0].routine)(registers);
    CHECK_EQUAL(registers.rax, 30U);
}

/* A photo of the page tells what works, so nothing there may cover something else. */
TEST(makesALongResultSmaller) {
    test::start("sixty_fps=1\n");
    FakeGraphics game;
    test::openMenu();
    test::choose("Camera & HUD Menu");
    test::choose("Frame Rate & Graphics");
    const auto speedRow = [] {
        for (const auto &[id, object] : fakeGfx.objects) {
            if (object.html.find("limit 60") != std::string::npos) {
                return object.html;
            }
        }
        return std::string();
    };
    test::press(buttons::padUp);
    const std::string normal = speedRow();
    CHECK(!normal.empty());
    fakeGfx.letterWidth = 40.0;
    test::press(buttons::padUp);
    CHECK(!speedRow().empty());
    CHECK(speedRow() != normal);
}

TEST(tellsWhenTheGameRefuses) {
    test::start("sixty_fps=1\npicture_size=1\n");
    FakeGraphics game;
    test::frame();
    test::game.host.shared->codeHooks.requests[1].state = State::Refused;
    test::game.host.shared->codeHooks.requests[2].state = State::Refused;
    CHECK_EQUAL(told("60 FPS"), "1 of 2 refused");
    CHECK_EQUAL(told("Picture size"), "refused");
}

TEST(leavesAnUnknownFrameLimitAlone) {
    test::start("sixty_fps=1\n");
    FakeGraphics game;
    game.shortest = 5000.0F;
    test::frames(3);
    CHECK_EQUAL(game.time, 33333U);
    CHECK_EQUAL(game.shortest, 5000.0F);
    CHECK_EQUAL(told("60 FPS"), "other times in the game");
}

TEST(asksTheGameForLowerGraphics) {
    test::start("shadow_quality=2\nreflection_quality=1\n");
    FakeGraphics game;
    test::frames(100);
    CHECK_EQUAL(game.get(FakeGraphics::shadows), 2U);
    CHECK(game.takeOver());
    CHECK_EQUAL(game.get(FakeGraphics::shadows), 1U);
    CHECK_EQUAL(game.get(FakeGraphics::softShadows), 0U);
    CHECK_EQUAL(game.get(FakeGraphics::tracedShadows), 0U);
    CHECK_EQUAL(game.get(FakeGraphics::reflections), 0U);
    CHECK_EQUAL(game.get(FakeGraphics::fogLight), 1U);
    CHECK_EQUAL(game.get(0xe10), 3840U);
    test::frames(100);
    CHECK(!game.takeOver());

    /* and for the normal ones again */
    test::openMenu();
    test::choose("Camera & HUD Menu");
    test::choose("Frame Rate & Graphics");
    CHECK(test::select("Shadows"));
    test::press(buttons::padLeft);
    test::press(buttons::padLeft);
    test::frames(100);
    CHECK(game.takeOver());
    CHECK_EQUAL(game.get(FakeGraphics::shadows), 2U);
    CHECK_EQUAL(game.get(FakeGraphics::softShadows), 1U);
    CHECK_EQUAL(game.get(FakeGraphics::tracedShadows), 0x0101U);
    CHECK_EQUAL(game.get(FakeGraphics::reflections), 0U);
}

TEST(asksForNothingWhileTheGameIsBusyOrAnother) {
    test::start("shadow_quality=1\n");
    FakeGraphics game;
    game.manager[0x22f3] = 1;
    test::frames(100);
    CHECK_EQUAL(game.manager[FakeGraphics::ask], 0);

    game.manager[0x22f3] = 0;
    game.setBoth(0xe10, 1234);
    test::frames(100);
    CHECK_EQUAL(game.manager[FakeGraphics::ask], 0);
    CHECK_EQUAL(told("Graphics"), "other: 2 8 1234 2160 30");
}

/* What tells that they are loaded may be elsewhere in another version. */
TEST(waitsForTheSettingsToLoadButNotForever) {
    test::start("shadow_quality=1\n");
    FakeGraphics game;
    game.set(0x800, 1);
    test::frames(300);
    CHECK_EQUAL(game.manager[FakeGraphics::ask], 0);
    CHECK_EQUAL(told("Graphics"), "loading: 1 8 3840 2160 30");
    test::frames(500);
    CHECK(game.takeOver());
}

/* The game takes over all of its second copy, so an old one would change other settings too. */
TEST(bringsAnOldCopyUpToDateFirst) {
    test::start("shadow_quality=1\n");
    FakeGraphics game;
    constexpr size_t other = 0xc70;
    constexpr size_t head = 0x824;
    game.set(other, 5);
    game.set(other + FakeGraphics::copy, 4);
    game.set(head + FakeGraphics::copy, 77);
    test::frames(200);
    CHECK_EQUAL(game.get(head + FakeGraphics::copy), 77U);
    CHECK(game.takeOver());
    CHECK_EQUAL(game.get(other), 5U);
    CHECK_EQUAL(game.get(FakeGraphics::shadows), 1U);
}

/* Each copy may have something of its own, and some parts may never be the same. */
TEST(leavesWhatACopyPointsToAlone) {
    test::start("shadow_quality=1\n");
    FakeGraphics game;
    constexpr size_t pointer = 0xb00;
    constexpr size_t restless = 0xb20;
    const uint64_t first = 0x880012340;
    const uint64_t second = 0x880056780;
    std::memcpy(&game.manager[pointer], &first, sizeof first);
    std::memcpy(&game.manager[pointer + FakeGraphics::copy], &second, sizeof second);
    for (uint32_t i = 0; i < 200; i++) {
        game.set(restless, i);
        test::frame();
    }
    uint64_t now = 0;
    std::memcpy(&now, &game.manager[pointer + FakeGraphics::copy], sizeof now);
    CHECK_EQUAL(now, second);
    CHECK_EQUAL(game.manager[FakeGraphics::ask], 1);
}

/* Some settings only change when the game starts anew. */
TEST(doesNotAskForeverForWhatTheGameDoesNotTake) {
    test::start("shadow_quality=1\n");
    FakeGraphics game;
    int32_t asked = 0;
    for (int32_t i = 0; i < 1000; i++) {
        test::frame();
        if (game.manager[FakeGraphics::ask] != 0) {
            asked++;
            game.manager[FakeGraphics::ask] = 0;
            game.setBoth(FakeGraphics::shadows, 2);
        }
    }
    CHECK_EQUAL(asked, 4);
}

TEST(makesThePictureSmaller) {
    test::start();
    FakeGraphics game;
    test::frames(3);
    CHECK(test::game.host.shared->codeHooks.requests[0].state == State::Free);

    test::start("picture_size=2\n");
    FakeGraphics again;
    test::frame();
    const CodeHookBox::Request &request = test::game.host.shared->codeHooks.requests[0];
    CHECK(request.state == State::Asked);
    CHECK_EQUAL(request.place, reinterpret_cast<uint64_t>(&again.scaleCode));
    CHECK_EQUAL(request.codeSize, 8U);

    float block[0x26] = {};
    block[0x24] = 0.25F;
    Registers registers = {};
    registers.rdi = reinterpret_cast<uintptr_t>(block);
    auto *const routine = reinterpret_cast<CodeHook::Routine *>(request.routine);
    CHECK(routine(registers) == CodeHook::Next::Return);
    CHECK_EQUAL(block[0x24], 0.5F);
    CHECK_EQUAL(block[0x25], 0.5F);
}

TEST(changesTheDrawDistanceAndBringsItBack) {
    test::start("draw_distance=2\n");
    FakeGraphics game;
    test::frames(3);
    CHECK_EQUAL(game.distance, 1.5F);
    game.distance = 1.0F; /* the game sets it now and then */
    test::frame();
    CHECK_EQUAL(game.distance, 1.5F);
    test::openMenu();
    test::choose("Camera & HUD Menu");
    test::choose("Frame Rate & Graphics");
    CHECK(test::select("Draw distance"));
    test::press(buttons::padLeft);
    test::press(buttons::padLeft);
    CHECK_EQUAL(game.distance, 1.0F);
}

/* Every row that the tab names is still in the menu. */
TEST(hasAllRowsOfTheTab) {
    test::start();
    int32_t rows = 0;
    int32_t sections = 0;
    for (const Item &item : gameTab.items) {
        CHECK(std::string(item.label()) != "");
        if (item.kind() == ItemKind::Section) {
            sections++;
        } else {
            CHECK(item.kind() == ItemKind::Toggle || item.kind() == ItemKind::Choice);
            CHECK(item.explanation() != nullptr);
            rows++;
        }
    }
    CHECK_EQUAL(sections, 4);
    CHECK_EQUAL(rows, 19);
}
