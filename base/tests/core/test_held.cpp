#include "check.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "ol/memory.hpp"

using namespace ol;

namespace {

/* A part of the game, whose file starts a little before it. */
struct Numbers {
    float first = 1.0F;
    float second = 2.0F;

    Numbers() {
        test::start();
        test::game.host.imageBase = addressOf(first) - 0x100;
        test::frame();
    }

    Numbers(const Numbers &) = delete;
    Numbers &operator=(const Numbers &) = delete;

    ~Numbers() { test::onFrame = nullptr; }

    static uintptr_t addressOf(const float &number) { return reinterpret_cast<uintptr_t>(&number); }
};

Numbers *numbers;

} // namespace

TEST(aNumberStaysWhateverTheGameWrites) {
    Numbers game;
    numbers = &game;
    test::onFrame = [] { memory::hold(Numbers::addressOf(numbers->first), 0.5F); };
    test::frame();
    CHECK_EQUAL(game.first, 0.5F);

    /* Each hook puts it back. */
    game.first = 0.2F;
    ol_core_pad(0, 0, 0, 0, 0);
    CHECK_EQUAL(game.first, 0.5F);
    game.first = 0.2F;
    ol_core_sound(nullptr, false);
    CHECK_EQUAL(game.first, 0.5F);
    game.first = 0.2F;
    ol_core_render(nullptr);
    CHECK_EQUAL(game.first, 0.5F);
    game.first = 0.2F;
    ol_core_tick(); /* also without a new frame */
    CHECK_EQUAL(game.first, 0.5F);
    CHECK_EQUAL(game.second, 2.0F);

    /* Until nobody asks for it. */
    test::onFrame = nullptr;
    test::frame();
    game.first = 0.2F;
    ol_core_sound(nullptr, false);
    test::frame();
    CHECK_EQUAL(game.first, 0.2F);
}

TEST(aNumberIsLeftAloneWithoutFrames) {
    Numbers game;
    numbers = &game;
    test::onFrame = [] { memory::hold(Numbers::addressOf(numbers->first), 0.5F); };
    test::frame();
    test::game.clock += 1'000'000; /* microseconds, such as in the pause menu */
    game.first = 0.2F;
    ol_core_sound(nullptr, false);
    ol_core_pad(0, 0, 0, 0, 0);
    CHECK_EQUAL(game.first, 0.2F);
    test::frame();
    CHECK_EQUAL(game.first, 0.5F);
}

TEST(onlyNumbersOfTheGameCanBeHeld) {
    Numbers game;
    constexpr int32_t most = 32;
    CHECK(!memory::hold(0, 1.0F));
    test::game.host.imageBase = 0x100;
    CHECK(!memory::hold(Numbers::addressOf(game.first), 1.0F)); /* too far away */
    test::game.host.imageBase = Numbers::addressOf(game.first) - 0x100;
    for (int32_t i = 0; i < most; i++) {
        CHECK(memory::hold(Numbers::addressOf(game.second), 3.0F));
    }
    CHECK(!memory::hold(Numbers::addressOf(game.first), 3.0F));
    CHECK_EQUAL(game.first, 1.0F);
    test::frame();
}
