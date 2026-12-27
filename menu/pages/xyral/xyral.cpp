#include "xyral/xyral.hpp"

#include "common/performance.hpp"
#include "misc/photo.hpp"
#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr int32_t finaleRockets = 24;

/* The player wants to see whether it helps. */
void performanceChanged() {
    if (!performanceMode) {
        return;
    }
    for (const Feature *feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            if (setting.toggle() && sameText(setting.key(), "fps")) {
                *setting.toggle() = true;
            }
        }
    }
}

constexpr Setting performanceSettings[] = {
    {"performance_mode", performanceMode, false},
};

constexpr Item items[] = {
    Submenu("One-tap modes", modesPage).icon(icons::bolt).about("Switch on several mods at once"),
    Submenu("Chaos Roulette", roulettePage)
        .icon(icons::cards)
        .about("A countdown, then something random happens: good, bad or just loud"),
    Submenu("Race & Stunt Maker", racePage)
        .icon(icons::raceFlag)
        .about("Build a track with gates and ramps, then race against your best time"),
    Submenu("Photo Mode", photoPage).icon(icons::cctv).about("Stop the world and fly around with a camera"),
    Toggle("Performance mode", performanceMode)
        .icon(icons::engine)
        .onChange(performanceChanged)
        .needs(needs<menu::natives::trafficDensity, menu::natives::peopleDensity>)
        .about("Fewer cars and people, no blur or glow, so the frame rate may be better; shows FPS"),
    Section("Right now"),
    Action("Surprise me", spinRoulette).icon(icons::star).about("One spin of the roulette, at once"),
    Action("Fast car", spawnFastCar).icon(icons::carSport).needs(needs<vehicleNeeds>).about("A random one of the best"),
    Action("Fireworks finale", [] { startFireworks(finaleRockets); })
        .needs(needs<natives::explosion>)
        .about("A show in the sky around you; it hurts nobody"),
    Section("Look"),
    Submenu("Menu looks", menuLooksPage).icon(icons::screen).about("Another layout, colours and fonts in one press"),
    Choice("Live theme", liveTheme, liveThemeNames)
        .icon(icons::brush)
        .about("Moves the colours of the menu; your own colours come back with Still"),
    Toggle("XyraL tag", showsTag)
        .icon(icons::clock)
        .about("The menu's name on the screen, with the time and your speed"),
    Section("Reset"),
    Action("Everything off", switchAllOff).icon(icons::cross).about("Switches off every mod, also the one-tap modes"),
};

} // namespace

const Feature performanceFeature = {.settings = performanceSettings};

const Page xyralPage = {.title = "XyraL Menu", .items = items};
