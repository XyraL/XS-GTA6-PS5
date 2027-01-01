#include "check.hpp"
#include "game.hpp"

#include "settings/settings.hpp"
#include "xyral/xyral.hpp"

#include "ol/ol.hpp"

#include <random>
#include <string>

using namespace ol;

namespace {

constexpr const char *lookNames[] = {"Iced Out",   "Vice Dock", "Neon Night",   "Stealth",
                                     "Two panels", "One panel", "First version"};

/* From an open menu of any look, back to its first page or section. */
void use(const char *look) {
    CHECK(test::choose("Menu looks"));
    CHECK(test::choose(look));
    test::press(buttons::circle);
}

void openCustomize() {
    test::openMenu();
    CHECK(test::choose("Settings Menu"));
    CHECK(test::choose("Customize Menu"));
}

bool isStyle(MenuStyle style, RowStyle rows) {
    return config.theme.style == static_cast<int32_t>(style) && config.theme.rowStyle == static_cast<int32_t>(rows);
}

} // namespace

/* Somebody with the settings of the first version sees the new look, on the side of the screen they chose. */
TEST(theNewLookComesOnceAndThenStaysAsItIs) {
    test::start("look_version=0\nmenu_style=0\nmenu_scale=140\nanchor=2\noffset_x=40\nlive_theme=2\n");
    test::frame(); /* features start with the first one */
    CHECK(isStyle(MenuStyle::Dock, RowStyle::Cards));
    CHECK_EQUAL(config.theme.scale, 115);
    CHECK_EQUAL(config.theme.anchor, 2);
    CHECK_EQUAL(liveTheme, 0);
    test::openMenu();
    test::press(test::openCombo);
    CHECK(test::game.saved.find("look_version=2\n") != std::string::npos);

    const std::string changed = test::game.saved + "menu_style=0\nmenu_scale=90\n";
    test::start(changed.c_str());
    test::frame();
    CHECK(isStyle(MenuStyle::Classic, RowStyle::Cards));
    CHECK_EQUAL(config.theme.scale, 90);
}

TEST(everyLookCanBeChosen) {
    test::start();
    openCustomize();
    for (const char *look : lookNames) {
        use(look);
        CHECK(test::shows("Menu looks"));
    }
    CHECK(isStyle(MenuStyle::Classic, RowStyle::Bars));
}

TEST(theDockGoesThroughTheSections) {
    test::start("look_version=0\n");
    test::openMenu();
    CHECK(test::shows(">Vexx<"));
    test::press(buttons::r1);
    CHECK(test::shows(">LINK<"));
    test::press(buttons::r1);
    CHECK(test::shows(">Self<"));
    test::press(buttons::l1);
    test::press(buttons::l1);
    test::press(buttons::l1);
    CHECK(test::shows(">Settings<"));
}

TEST(resetGoesToTheNewLook) {
    test::start("menu_style=1\nrow_style=0\n");
    test::openMenu();
    for (int32_t i = 0; i < 20 && !test::shows("Customize Menu"); i++) {
        test::press(buttons::r1);
    }
    CHECK(test::choose("Customize Menu"));
    CHECK(test::choose("Layout"));
    CHECK(test::choose("Reset layout"));
    CHECK(isStyle(MenuStyle::Dock, RowStyle::Cards));
}

/* Every section from top to bottom, and then a lot of buttons without a plan. */
TEST(everySectionIsDrawnInEveryLook) {
    for (const char *look : lookNames) {
        test::start();
        openCustomize();
        use(look);
        for (int32_t section = 0; section < 15; section++) {
            for (int32_t row = 0; row < 32; row++) {
                test::press(buttons::padDown);
            }
            test::press(buttons::r1);
        }
        std::minstd_rand random(1); // NOLINT(cert-msc32-c,cert-msc51-cpp): the same in every run
        constexpr uint32_t pressed[] = {buttons::padDown, buttons::padDown, buttons::padUp, buttons::padRight,
                                        buttons::cross,   buttons::cross,   buttons::r1,    buttons::circle};
        for (int32_t i = 0; i < 1500; i++) {
            test::press(pressed[random() % 8]);
        }
    }
}
