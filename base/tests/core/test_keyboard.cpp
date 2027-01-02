#include "check.hpp"
#include "fake_gfx.hpp"
#include "fake_keyboard.hpp"
#include "fake_system_keyboard.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "ol/input.hpp"
#include "ol/keyboard.hpp"

#include <algorithm>

using namespace ol;
using fake::Keyboard;
using fake::SystemKeyboard;

namespace {

constexpr const char *onTheConsole = "system_keyboard=1\n";

std::string typed;

void keep(const char *text) {
    typed = text;
}

void open(const char *start = "") {
    test::start();
    typed = "nothing";
    CHECK(typeText("Name", start, keep));
    test::frame();
}

/* For so many frames, which are as long as a tick. */
void hold(uint32_t button, int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame(button);
    }
}

} // namespace

/* --- Ours ------------------------------------------------------------------------------------ */

TEST(typesAText) {
    open();
    CHECK(isTyping());
    CHECK(!typeText("Other", "", keep));
    CHECK(test::shows(">Name<"));
    CHECK(test::shows(">q<"));
    Keyboard::type("Bar 7.5:-/");
    CHECK_EQUAL(Keyboard::text(), "Bar 7.5:-/");
    CHECK_EQUAL(typed, "nothing");
    test::press(buttons::r2);
    CHECK_EQUAL(typed, "Bar 7.5:-/");
    CHECK(!isTyping());
    test::frame();
    CHECK(!test::shows(">q<"));
}

TEST(everyLetterOfAPasswordHasAKey) {
    open();
    for (char letter = '!'; letter <= '~'; letter++) {
        const std::string text(1, letter);
        Keyboard::clear();
        Keyboard::type(text);
        CHECK_EQUAL(Keyboard::text(), text);
    }
    Keyboard::clear();
    Keyboard::type("Caf\u00e9 \u20ac\u00df");
    Keyboard::confirm("\u00dcber \u00f1");
    CHECK_EQUAL(typed, "\u00dcber \u00f1");
}

/* A tap is for one letter, two are for all that follow. */
TEST(shiftAndSymbols) {
    open();
    test::press(buttons::cross);
    test::press(buttons::l2);
    CHECK(test::shows(">G<"));
    test::press(buttons::cross);
    CHECK(test::shows(">g<"));
    test::press(buttons::cross);
    test::press(buttons::l2);
    test::press(buttons::l2);
    CHECK(test::shows(">CAPS<"));
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::press(buttons::l2);
    test::press(buttons::cross);
    CHECK_EQUAL(Keyboard::text(), "gGgGGg");
    test::press(buttons::l3);
    CHECK(test::shows(">abc<"));
    test::press(buttons::cross);
    test::press(buttons::cross);
    test::press(buttons::l3);
    test::press(buttons::cross);
    CHECK_EQUAL(Keyboard::text(), "gGgGGg^^g");
}

TEST(theWideKeysDoWhatTheyAreFor) {
    open("ab");
    const auto use = [](WideKey key) {
        Keyboard::goTo(letterRows, static_cast<int32_t>(key) * columnsOfWideKey);
        test::press(buttons::cross);
    };
    use(WideKey::Delete);
    use(WideKey::Space);
    use(WideKey::Shift);
    Keyboard::goTo(1, 0);
    test::press(buttons::cross);
    use(WideKey::Symbols);
    Keyboard::goTo(1, 0);
    test::press(buttons::cross);
    CHECK_EQUAL(Keyboard::text(), "a Q!");
    use(WideKey::Done);
    CHECK_EQUAL(typed, "a Q!");
    CHECK(!isTyping());
}

TEST(typesInTheMiddleOfAText) {
    open("Caf\u00e9s");
    CHECK_EQUAL(keyboardView().letters, 5);
    test::press(buttons::l1);
    test::press(buttons::square); /* a letter of two bytes */
    CHECK_EQUAL(Keyboard::text(), "Cafs");
    Keyboard::type("e");
    CHECK_EQUAL(Keyboard::text(), "Cafes");
    for (int32_t i = 0; i < 8; i++) {
        test::press(buttons::l1);
    }
    test::press(buttons::square); /* nothing is in front of it */
    Keyboard::type("2");
    CHECK_EQUAL(Keyboard::text(), "2Cafes");
    for (int32_t i = 0; i < 8; i++) {
        test::press(buttons::r1);
    }
    Keyboard::type("3");
    CHECK_EQUAL(Keyboard::text(), "2Cafes3");
}

TEST(aTextIsNotLongerThanItMayBe) {
    open("\u20ac123456789012345678901234567890123456789 and more");
    CHECK_EQUAL(keyboardView().letters, longestTyped);
    Keyboard::type("x");
    CHECK_EQUAL(keyboardView().letters, longestTyped);
    test::press(buttons::square);
    Keyboard::type("\u20ac");
    test::press(buttons::r2);
    CHECK_EQUAL(typed, "\u20ac12345678901234567890123456789012345678\u20ac");
}

TEST(goesAroundTheEdges) {
    open();
    Keyboard::goTo(0, 0);
    test::press(buttons::padLeft);
    CHECK_EQUAL(keyboardView().column, keyColumns - 1);
    test::press(buttons::padUp);
    CHECK_EQUAL(keyboardView().row, letterRows);
    test::press(buttons::padRight);
    CHECK_EQUAL(keyboardView().column / columnsOfWideKey, 0);
    test::press(buttons::padDown);
    CHECK_EQUAL(keyboardView().row, 0);
}

TEST(aHeldButtonRepeats) {
    open("0123456789012345678901234567890123456789");
    hold(buttons::square, 12);
    CHECK_EQUAL(keyboardView().letters, longestTyped - 1);
    hold(buttons::square, 7);
    CHECK_EQUAL(keyboardView().letters, longestTyped - 4);
    test::frame();
    Keyboard::goTo(1, 0);
    hold(buttons::padRight, 19);
    CHECK_EQUAL(keyboardView().column, 4);
    test::frame();
    hold(buttons::cross, 40); /* a letter does not, as some press slowly */
    CHECK_EQUAL(keyboardView().letters, longestTyped - 3);
}

TEST(theLeftStickMovesToo) {
    open();
    Keyboard::goTo(1, 3);
    const auto tilt = [](int8_t x, int8_t y, int32_t frames = 1) {
        test::game.leftStick = {.x = x, .y = y};
        test::frames(frames);
    };
    tilt(40, 0); /* not far enough */
    CHECK_EQUAL(keyboardView().column, 3);
    tilt(100, 20);
    CHECK_EQUAL(keyboardView().column, 4);
    tilt(60, 20, 5); /* still the same way */
    CHECK_EQUAL(keyboardView().column, 4);
    tilt(100, 0, 8);
    CHECK_EQUAL(keyboardView().column, 5);
    tilt(0, 0);
    tilt(0, -128);
    CHECK_EQUAL(keyboardView().row, 0);
    tilt(0, 0);
}

/* The one who types stands still, does not shoot and cannot pause the game. */
TEST(theKeyboardHasTheWholeController) {
    open();
    test::game.leftStick = {.x = 90, .y = -128};
    test::game.rightStick = {.x = -70, .y = 30};
    const uint32_t all = buttons::r2 | buttons::options | buttons::r3 | buttons::padRight | buttons::touchpad;
    test::frame(buttons::square);
    CHECK_EQUAL(test::frame(all & ~buttons::r2) & all, all & ~buttons::r2 | buttons::r2);
    CHECK_EQUAL(test::game.seenLeftStick.x, 0);
    CHECK_EQUAL(test::game.seenLeftStick.y, 0);
    CHECK_EQUAL(test::game.seenStick.x, 0);
    CHECK_EQUAL(test::game.seenStick.y, 0);
    CHECK_EQUAL(test::game.seenTriggers, 0);
    CHECK_EQUAL(padInput().held, 0U);
    CHECK_EQUAL(padInput().leftStick.x, 0);
    CHECK(!isMenuOpen()); /* although that opens it */
    test::frame();

    /* Neither the game nor a feature sees the button that ended it. */
    test::frame(buttons::r2);
    CHECK(!isTyping());
    CHECK_EQUAL(test::frame(buttons::r2), buttons::r2);
    CHECK_EQUAL(test::game.seenTriggers, 0x00FF);
    CHECK_EQUAL(padInput().held, 0U);
    CHECK_EQUAL(test::game.seenLeftStick.x, 90);
    test::frame();
    CHECK_EQUAL(padInput().released, 0U);
    CHECK_EQUAL(test::frame(buttons::r2), 0U);
    CHECK_EQUAL(test::game.seenTriggers, 0xFFFF);
    CHECK(padInput().isPressed(buttons::r2));
}

/* Without frames, such as while the game loads, nobody would give the controller back. */
TEST(aLostKeyboardGivesTheControllerBack) {
    open();
    PadAnswer answer = {};
    for (int32_t i = 0; i < 61; i++) {
        answer = ol_core_pad(0, 100, 0, 0, 0);
    }
    answer = ol_core_pad(buttons::cross, 100, 0, 0, 0);
    CHECK_EQUAL(answer.hidden, 0U);
    CHECK_EQUAL(answer.leftX, 228);

    /* Nor when it cannot be seen. */
    open();
    test::game.isHudVisible = false;
    test::frames(200);
    CHECK(!isTyping());
    CHECK_EQUAL(typed, "nothing");
    CHECK(!typeText("Name", "", keep));
}

TEST(aCancelledTextIsNotUsed) {
    open("Old");
    Keyboard::type("er");
    Keyboard::cancel();
    CHECK(!isTyping());
    CHECK_EQUAL(typed, "nothing");
}

/* Such as the password after the address. */
TEST(oneTextCanFollowAnother) {
    test::start();
    typed.clear();
    CHECK(typeText("First", "", [](const char *text) {
        typed = text;
        typeText("Second", text, [](const char *second) { typed += second; });
    }));
    Keyboard::type("one");
    test::frame(buttons::r2);
    hold(buttons::r2, 3); /* still the same press */
    CHECK_EQUAL(Keyboard::title(), "Second");
    CHECK_EQUAL(typed, "one");
    test::frame();
    test::press(buttons::r2);
    CHECK_EQUAL(typed, "oneone");
}

TEST(theKeyboardLooksLikeTheMenu) {
    open("0123456789");
    fakeGfx.hasButtonIcons = true;
    CHECK(test::shows(">10 / 40<"));
    for (const char *const label : {">Space<", ">Delete<", ">Done<", ">Shift<", ">#+=<", ">Type<", ">Cancel<"}) {
        CHECK(test::shows(label));
    }
    for (const int32_t button : {16, 30, 31, 32, 33, 34, 35, 36, 37}) {
        CHECK(std::ranges::count(fakeGfx.buttonIcons, button) > 0);
    }
    config.theme.scale = layout::scale.max;
    test::frames(2);
    CHECK(test::shows(">Space<"));
}

TEST(theKeyboardWorksWithoutPicturesOfButtons) {
    test::start();
    fakeGfx.hasButtonIcons = false;
    CHECK(typeText("Name", "", keep));
    test::frames(2);
    CHECK(test::shows(">Triangle<"));
    CHECK(test::shows(">Space<"));
}

/* The movie of the HUD comes and goes with the save. */
TEST(theKeyboardStaysWithANewHud) {
    open("Some");
    FakeMovie next(FakeMovie::hudPath, 10);
    test::game.hud->replaceWith(&next);
    test::game.hud->render(FakeMovie::readyRenders);
    test::frames(2);
    CHECK(isTyping());
    CHECK(test::shows(">Some<"));
    CHECK(test::shows(">q<"));
    test::game.hud->replaceWith(nullptr);
}

TEST(aNumberOfTheMenuCanBeTyped) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Inner"));
    CHECK(test::select("Speed"));
    CHECK(test::shows(">Type<"));
    test::press(buttons::cross);
    CHECK(isTyping());
    CHECK_EQUAL(Keyboard::title(), "Speed");
    CHECK_EQUAL(Keyboard::text(), "3");
    Keyboard::confirm("8");
    CHECK_EQUAL(test::speed, 8);
    CHECK(test::shows(">8x<"));

    test::press(buttons::cross);
    Keyboard::confirm("fast");
    CHECK_EQUAL(test::speed, 8);
    CHECK(test::shows("not a number"));

    test::press(buttons::cross);
    Keyboard::cancel();
    CHECK_EQUAL(test::speed, 8);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("speed=8\n") != std::string::npos);
}

/* --- The one of the console ------------------------------------------------------------------ */

TEST(oursIsThereWithoutTheOneOfTheConsole) {
    test::start(onTheConsole); /* which this version of the game does not have */
    CHECK(typeText("Name", "", keep));
    CHECK(test::frame(buttons::r1) == ~0U || isTyping());
    Keyboard::cancel();
}

TEST(theConsoleTypesAText) {
    test::start(onTheConsole);
    SystemKeyboard::use();
    typed.clear();
    CHECK(typeText("Name", "Caf\u00e9 \u20ac", keep));
    CHECK(isTyping());
    CHECK(!typeText("Name", "", keep));
    CHECK(SystemKeyboard::title == u"Name");
    CHECK(SystemKeyboard::start == u"Caf\u00e9 \u20ac");
    test::frames(3);
    CHECK_EQUAL(typed, "");
    SystemKeyboard::confirm("Bar");
    CHECK_EQUAL(typed, "Bar");
    CHECK(!isTyping());
}

TEST(aTextCancelledOnTheConsoleIsNotUsed) {
    test::start(onTheConsole);
    SystemKeyboard::use();
    typed.clear();
    CHECK(typeText("Name", "", keep));
    SystemKeyboard::cancel();
    CHECK(!isTyping());
    CHECK_EQUAL(typed, "");
}

TEST(theKeyboardOfTheConsoleStaysAwayFromOtherScreens) {
    test::start(onTheConsole);
    SystemKeyboard::use();
    SystemKeyboard::showSystemScreen(true);
    CHECK(!typeText("Name", "", keep));
    SystemKeyboard::showSystemScreen(false);
    CHECK(typeText("Name", "", keep));
}
