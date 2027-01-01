#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "settings/settings.hpp"
#include "style/style.hpp"
#include "xyral/xyral.hpp"

#include "ol/ol.hpp"
#include "ol/quick_wheel.hpp"

#include <string>
#include <utility>

/* Customize Menu, and what somebody finds after the update to Vexx. */

using namespace ol;

namespace {

void openCustomize(const char *page = nullptr) {
    test::openMenu();
    CHECK(test::choose("Settings Menu"));
    CHECK(test::choose("Customize Menu"));
    if (page) {
        CHECK(test::choose(page));
    }
}

int32_t accentOf(const std::string &name) {
    for (int32_t i = 0; accentNames[i]; i++) {
        if (name == accentNames[i]) {
            return i;
        }
    }
    return -1;
}

/* Numbers as the settings file has them. */
std::string code(uint32_t number) {
    constexpr const char *digits = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_";
    std::string text;
    for (uint32_t shift = 36; shift > 0; shift -= 6) {
        text += digits[static_cast<uint64_t>(number) >> (shift - 6) & 0x3fU];
    }
    return text;
}

std::string rowCode(const char *page, const char *row) {
    return code(textKeyOf(page)) + code(textKeyOf(row));
}

bool hasPage(const Page &page, const std::string &title, const std::string &row, int32_t level = 0) {
    for (const Item &item : page.items) {
        if (title == page.title && row == item.label()) {
            return true;
        }
        if (item.kind() == ItemKind::Submenu && level < 6 && hasPage(item.page(), title, row, level + 1)) {
            return true;
        }
    }
    return false;
}

} // namespace

/* Whoever had Crimson with the menu of the first version finds it on My looks. */
TEST(theFormerLookIsKept) {
    test::start("look_version=1\naccent=4\nmenu_style=0\nrow_style=0\nmenu_scale=130\nanchor=1\n"
                "color_options=#112233\n");
    test::frame();
    CHECK_EQUAL(config.theme.accent, accentOf("Iced Out"));
    CHECK_EQUAL(config.theme.scale, 115);
    CHECK_EQUAL(config.theme.anchor, 1);
    CHECK(useKeptLook(myLooks - 1));
    CHECK_EQUAL(config.theme.accent, accentOf("Crimson"));
    CHECK_EQUAL(config.theme.style, static_cast<int32_t>(MenuStyle::Classic));
    CHECK_EQUAL(config.theme.scale, 130);
    CHECK_EQUAL(config.theme.colors[static_cast<int32_t>(ColoredPart::RowText)], 0x112233U);
    CHECK_EQUAL(config.theme.anchor, 1);
    CHECK(!useKeptLook(0));
}

TEST(everyFormerThemeStillHasOne) {
    for (int32_t accent = 0; accent < 22; accent++) {
        test::start(("look_version=1\naccent=" + std::to_string(accent) + "\n").c_str());
        test::frame();
        CHECK(useKeptLook(myLooks - 1));
        CHECK(accent == 0 || config.theme.accent != accentOf("XyraL")); /* what a name that is not there becomes */
    }
}

TEST(aLookIsKeptAndComesBack) {
    test::start("look_version=2\naccent=2\nmenu_scale=130\nshow_icons=0\nlive_theme=2\ncolor_selection_left=#123456\n");
    openCustomize("My looks");
    test::frames(3);
    CHECK(test::shows(">empty<"));
    CHECK(test::choose("Keep as look 1"));
    CHECK(test::shows((">" + std::string(accentNames[2]) + "<").c_str()));
    test::press(test::openCombo);
    const std::string saved = test::game.saved;

    test::start((saved + "accent=5\nmenu_scale=90\nshow_icons=1\nlive_theme=0\n").c_str());
    openCustomize("My looks");
    CHECK_EQUAL(config.theme.scale, 90);
    CHECK(test::choose("Use look 1"));
    CHECK_EQUAL(config.theme.accent, 2);
    CHECK_EQUAL(config.theme.scale, 130);
    CHECK(!config.theme.showsIcons);
    CHECK_EQUAL(liveTheme, 2);
    liveTheme = 0;
    test::frames(2);
    CHECK_EQUAL(config.theme.colors[static_cast<int32_t>(ColoredPart::SelectionLeft)], 0x123456U);
}

TEST(aLookIsOnlyReplacedAfterASecondPress) {
    test::start("accent=2\n");
    openCustomize("My looks");
    CHECK(test::choose("Keep as look 2"));
    config.theme.accent = 6;
    test::press(buttons::cross);
    CHECK(test::game.help.find("Press again") != std::string::npos);
    CHECK(useKeptLook(1));
    CHECK_EQUAL(config.theme.accent, 2);
}

/* The file may have been changed by hand. */
TEST(aBrokenLookIsStillALook) {
    test::start(("my_looks=" + code(1) + std::string(500, '_') + "\n").c_str());
    CHECK(useKeptLook(0));
    CHECK(config.theme.accent >= 0 && config.theme.accent <= accentOf("Vaporwave"));
    CHECK(config.theme.scale >= layout::scale.min && config.theme.scale <= layout::scale.max);
    CHECK(config.theme.rows >= layout::rows.min && config.theme.rows <= layout::rows.max);
    test::openMenu();
    test::frames(5);
}

TEST(aRandomThemeIsAlwaysAnotherOne) {
    test::start("accent=3\nheader_picture=4\n");
    openCustomize();
    CHECK(test::select("Random theme"));
    for (int32_t i = 0; i < 60; i++) {
        const int32_t before = config.theme.accent;
        test::press(buttons::cross);
        CHECK(config.theme.accent != before);
        CHECK(config.theme.accent >= 0 && accentNames[config.theme.accent]);
    }
    CHECK_EQUAL(config.theme.picture, 0);
}

/* Every theme and every choice of a header has a picture. */
TEST(everyHeaderIsThere) {
    test::start();
    int32_t headers = 0;
    while (headerNames[headers]) {
        headers++;
    }
    for (int32_t accent = 0; accentNames[accent]; accent++) {
        CHECK(accents[accent].picture >= 0 && accents[accent].picture < headers - 1);
        CHECK(accents[accent].left != noColor && accents[accent].right != noColor);
    }
}

TEST(theTagCanHaveAnotherTextAndPlace) {
    test::start("xyral_tag=1\ntag_text=ALEX\ntag_corner=1\ntag_time=0\ntag_speed=0\n");
    test::frames(2);
    CHECK(test::shows("ALEX"));
    CHECK(!test::shows("VEXX"));
    test::start("xyral_tag=1\n");
    test::frames(2);
    CHECK(test::shows("VEXX"));
}

/* --- Rows that moved ------------------------------------------------------------------------- */

TEST(theQuickWheelFindsTheRowsThatMoved) {
    const std::pair<const char *, const char *> former[] = {
        {"Main Menu", "XyraL Menu"},  {"Main Menu", "Misc Menu"},       {"Main Menu", "Particles Menu"},
        {"XyraL Menu", "Live theme"}, {"XyraL Menu", "Chaos Roulette"}, {"Settings Menu", "Layout"},
        {"Misc Menu", "Radio Menu"},  {"Misc Menu", "Map Menu"},
    };
    std::string wheel = "quick_wheel=";
    for (const auto &[page, row] : former) {
        wheel += rowCode(page, row);
    }
    test::start((wheel + "\n").c_str());
    test::frame();
    test::openMenu();
    CHECK(test::choose("Settings Menu"));
    CHECK(test::choose("Quick wheel"));
    test::frame();
    for (const char *row : {"Vexx Menu", "Camera &amp; HUD Menu", "Particles Menu", "Live theme", "Chaos Roulette",
                            "Layout", "Radio Menu", "Map Menu"}) {
        CHECK(test::shows(row));
    }
    CHECK(!test::shows("no longer"));
}

/* What the table of moved rows points at. */
TEST(theNewPlacesAreThere) {
    test::start();
    const std::pair<const char *, const char *> places[] = {
        {"Main Menu", "Vexx Menu"},
        {"Main Menu", "Camera & HUD Menu"},
        {"Main Menu", "Vehicles Menu"},
        {"Main Menu", "Weapons Menu"},
        {"Main Menu", "Police Menu"},
        {"Vexx Menu", "Vexx Scripts"},
        {"World Menu", "Particles Menu"},
        {"World Menu", "Missions Menu"},
        {"Self Menu", "Stats Menu"},
        {"Self Menu", "Animations Menu"},
        {"People & Objects Menu", "Bodyguard Menu"},
        {"People & Objects Menu", "Object Spooner Menu"},
        {"Settings Menu", "Customize Menu"},
        {"Settings Menu", "About"},
        {"Customize Menu", "Menu looks"},
        {"Customize Menu", "Live theme"},
        {"Customize Menu", "Name tag"},
        {"World Menu", "Natural disasters"},
        {"Camera & HUD Menu", "FPV & attack drone"},
        {"Camera & HUD Menu", "Photo Mode"},
        {"Vexx Menu", "Chaos Roulette"},
        {"Customize Menu", "Theme"},
        {"Customize Menu", "Colours & Fonts"},
        {"Customize Menu", "Layout"},
        {"Vehicles Menu", "Radio Menu"},
        {"Missions Menu", "All missions"},
        {"Missions Menu", "QTE assist (buttons & sticks)"},
        {"Missions Menu", "Skip cutscenes"},
        {"People & Objects Menu", "Inspector Menu"},
        {"Camera & HUD Menu", "Player Camera"},
        {"Camera & HUD Menu", "Map Menu"},
        {"Police Menu", "Police vehicles"},
        {"Police Menu", "Never wanted"},
        {"Plates", "Plate text"},
        {"Plates", "Write my own plate"},
        {"Plates", "Random plate"},
        {"Personal vehicle", "Make this my personal vehicle"},
        {"Personal vehicle", "Bring my personal vehicle"},
        {"Personal vehicle", "Forget my personal vehicle"},
        {"Extras", "Max out nearby cars (chrome)"},
        {"Extras", "Fly a UFO"},
        {"Extras", "Disguise my vehicle"},
        {"Extras", "Disguise height (cm)"},
        {"Vehicles Menu", "Repair vehicle"},
        {"Stunts & tricks", "Drift mode (low tyre grip)"},
        {"Stunts & tricks", "Hydraulics (L1 + stick)"},
        {"Stunts & tricks", "Trick (in a car, X runs it)"},
        {"Stunts & tricks", "R1 stunt (hold R1)"},
        {"Stunts & tricks", "Spin"},
        {"Stunts & tricks", "Instant stop (L2+X)"},
        {"Stunts & tricks", "Speed limiter (km/h, 0 = off)"},
        {"Stunts & tricks", "Auto-drive to waypoint (driver)"},
        {"Car weapons & damage", "Car weapons (hold R3)"},
        {"Car weapons & damage", "Collision bomb"},
        {"Car weapons & damage", "Car on fire"},
        {"Car weapons & damage", "Kill engine"},
        {"Car weapons & damage", "Empty fuel"},
        {"Car weapons & damage", "Burst tyres"},
        {"Car weapons & damage", "Destroy body"},
        {"Car weapons & damage", "Explode vehicle"},
        {"Weapons Menu", "Aimbot"},
        {"People & Objects Menu", "Convoy"},
        {"People & Objects Menu", "Chauffeur"},
        {"People & Objects Menu", "Companions"},
        {"People & Objects Menu", "Other peds"},
        {"Self Menu", "Player actions"},
        {"Manage guards", "Delete all bodyguards"},
        {"Manage guards", "Guard to delete"},
        {"Manage guards", "Delete this guard"},
        {"Manage guards", "Kill all bodyguards"},
        {"Manage guards", "Send away"},
        {"Manage guards", "Delete"},
        {"World Menu", "Chaos & Gore"},
        {"Zombies & Purge", "Purge night"},
        {"Zombies & Purge", "They come for me too"},
        {"Zombies & Purge", "They bring weapons"},
        {"Zombies & Purge", "The city goes dark"},
        {"Zombies & Purge", "Zombie mode"},
        {"Zombies & Purge", "Zombies"},
        {"Zombies & Purge", "Spawn speed"},
        {"Zombies & Purge", "Difficulty"},
        {"Chaos & Gore", "More gore"},
    };
    for (const auto &[page, row] : places) {
        CHECK(hasPage(menuDefinition.firstPage, page, row));
    }
}

/* --- My mode --------------------------------------------------------------------------------- */

TEST(myModeSwitchesOnWhatWasKept) {
    test::start("god_mode=1\nsuper_jump=1\n");
    test::putRest(needs<Entity::invincibleNeeds>);
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("One-tap modes"));
    CHECK(test::choose("Start my mode"));
    CHECK(test::game.help.find("first") != std::string::npos);
    CHECK(test::choose("Keep what is on now"));
    CHECK(test::game.help.find(" has 2 mods now") != std::string::npos);
    switchAllOff();
    test::press(test::openCombo);
    const std::string saved = test::game.saved;
    CHECK(saved.find("god_mode=0\n") != std::string::npos);

    test::start(saved.c_str());
    test::putRest(needs<Entity::invincibleNeeds>);
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("One-tap modes"));
    CHECK(test::choose("Start my mode"));
    CHECK(test::game.help.find(" of 2 mods are on") != std::string::npos);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("god_mode=1\n") != std::string::npos);
    switchAllOff();
}
