#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "settings/settings.hpp"
#include "xyral/xyral.hpp"

#include "core/host.hpp"
#include "ol/ol.hpp"

#include <string>

using namespace ol;

namespace {

void open(const char *page) {
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    if (page) {
        CHECK(test::choose(page));
    }
}

/* So many seconds, in the steps that count. */
void wait(int32_t seconds) {
    for (int32_t i = 0; i < seconds * 10; i++) {
        test::game.clock += 100'000;
        test::frame();
    }
}

const Setting *settingOf(const std::string &key) {
    for (const Feature *feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            if (key == setting.key()) {
                return &setting;
            }
        }
    }
    return nullptr;
}

} // namespace

TEST(theMenuHasItsOwnName) {
    CHECK_EQUAL(version::menuName, "Vexx");
    /* The same folder as before the menu had its name, so that everybody keeps their settings. */
    CHECK_EQUAL(files::folder, "/data/xyralscripts");
    test::start();
    CHECK_EQUAL(accentNames[config.theme.accent], "Iced Out");
    test::openMenu();
    CHECK(test::choose("Settings Menu"));
    CHECK(test::choose("About"));
    CHECK(test::shows("OpenLeonidaMenu"));
    CHECK(test::shows("James St-Pierre"));
}

TEST(tellsAboutANewerVersion) {
    test::start();
    CHECK(config.autoUpdate);
    test::openMenu();
    CHECK(test::choose("Settings Menu"));
    UpdateBox &box = test::game.host.shared->update;
    box.state = static_cast<uint32_t>(UpdateState::Newest);
    test::frames(3);
    CHECK(test::shows(", the newest"));
    copyText(box.version, "9.9.9");
    box.state = static_cast<uint32_t>(UpdateState::Ready);
    test::frames(3);
    CHECK(test::shows("9.9.9 starts next time"));
    CHECK(test::choose("Update by itself"));
    CHECK(!config.autoUpdate);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("auto_update=0\n") != std::string::npos); /* as the loader looks for it */
}

TEST(liveThemesMoveAndGiveTheColorsBack) {
    constexpr uint32_t own = 0x123456;
    const auto left = static_cast<int32_t>(ColoredPart::SelectionLeft);
    test::start("color_selection_left=#123456\nlive_theme=2\n");
    test::openMenu();
    test::frames(3);
    const uint32_t first = config.theme.colors[left];
    CHECK(first != own);
    test::frames(20);
    CHECK(config.theme.colors[left] != first);
    test::press(test::openCombo); /* saves the moving colors */
    const std::string saved = test::game.saved;
    CHECK(saved.find("live_theme_kept=") != std::string::npos);

    test::start(saved.c_str());
    liveTheme = 0;
    test::frames(2);
    CHECK_EQUAL(config.theme.colors[left], own);
    CHECK_EQUAL(config.theme.colors[left + 1], noColor);
}

TEST(everyLiveThemeWorksWithEveryTheme) {
    test::start();
    test::openMenu();
    for (int32_t live = 0; liveThemeNames[live]; live++) {
        for (int32_t accent = 0; accentNames[accent]; accent++) {
            liveTheme = live;
            config.theme.accent = accent;
            for (int32_t i = 0; i < 200; i++) {
                test::frame();
                CHECK(live == 0 || config.theme.colors[0] <= 0xFFFFFFU);
            }
        }
    }
}

TEST(disablingAllModsKeepsTheLiveTheme) {
    test::start("live_theme=1\n");
    open(nullptr);
    CHECK(test::choose("Everything off"));
    CHECK_EQUAL(liveTheme, 1);
}

TEST(modesSwitchOnWhatThereIs) {
    test::start();
    test::putRest(needs<Entity::invincibleNeeds>);
    open("One-tap modes");
    CHECK(test::choose("Untouchable"));
    CHECK(*settingOf("god_mode")->toggle());
    CHECK(!*settingOf("rapid_fire")->toggle());
    CHECK(test::game.help.find("Untouchable") != std::string::npos);
    CHECK(test::game.help.find(" of 7 mods") != std::string::npos);
    switchAllOff();
    CHECK(!*settingOf("god_mode")->toggle());
}

/* A key that nobody has any more would be left out without a word. */
TEST(modesOnlyNameModsThatExist) {
    for (const char *key :
         {"god_mode",      "vehicle_god_mode",  "never_wanted",  "infinite_stamina", "infinite_breath",
          "no_ragdoll",    "seatbelt",          "infinite_ammo", "no_reload",        "no_recoil",
          "no_sway",       "rapid_fire",        "nitro",         "endless_nitro",    "max_performance",
          "infinite_fuel", "bulletproof_tyres", "auto_flip",     "super_jump",       "super_run",
          "super_punch",   "invisible",         "incognito",     "police_ignore",    "crimes_add_no_stars",
          "mute_pain",     "vehicle_jump",      "no_speed_cap"}) {
        const Setting *setting = settingOf(key);
        CHECK(setting && setting->toggle());
    }
}

TEST(theRouletteCountsDownAndSpins) {
    using TimeSet = test::Recorded<natives::timeSet>;
    using WeatherSet = test::Recorded<natives::weatherSet>;
    static constexpr int32_t noon[3] = {12, 0, 0};
    test::start("roulette_every=10\n");
    TimeSet::use();
    WeatherSet::use();
    test::putRest(needs<World::timeNeeds, World::weatherNeeds>);
    test::put(addresses::clock, noon);
    wait(12);
    CHECK_EQUAL(WeatherSet::count, 0); /* it is off at first */
    open("Chaos Roulette");
    CHECK(test::choose("Chaos Roulette"));
    test::press(test::openCombo);
    CHECK(test::shows("ROULETTE  "));
    wait(120);
    CHECK(WeatherSet::count >= 1);
    test::openMenu(); /* on the page where it was closed */
    CHECK(test::choose("Chaos Roulette"));
    const int32_t before = WeatherSet::count;
    wait(30);
    CHECK_EQUAL(WeatherSet::count, before);
}

TEST(theRouletteNeedsNothing) {
    test::start();
    for (int32_t i = 0; i < 50; i++) {
        spinRoulette();
        test::frame();
    }
}

TEST(fireworksEnd) {
    using Explosion = test::Recorded<natives::explosion>;
    test::start();
    Explosion::use();
    startFireworks(5);
    wait(10);
    CHECK_EQUAL(Explosion::count, 5);
}

TEST(theTagHidesBehindTheMenu) {
    test::start("xyral_tag=1\n");
    test::frames(2);
    CHECK(test::shows("VEXX"));
    test::openMenu();
    test::frames(2);
    CHECK(!test::shows("VEXX"));
}
