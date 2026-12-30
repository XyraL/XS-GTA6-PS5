#include "xyral/xyral.hpp"

#include "common/performance.hpp"
#include "files/files.hpp"
#include "originals/originals.hpp"
#include "pcmods/pcmods.hpp"
#include "scripts/scripts.hpp"
#include "settings/settings.hpp"
#include "xyral/powers.hpp"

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
    Submenu("Vexx Originals", originalsPage)
        .icon(icons::trophy)
        .about("Speed Bomb, Heat Check, Drift Points, Repo Man, Ride Swap, Midas Touch and Money Rain"),
    Submenu("Powers", powersPage)
        .icon(icons::star)
        .about("Go back 10 seconds, stop time around you, and travel through portals"),
    Submenu("One-tap modes", modesPage)
        .icon(icons::bolt)
        .about("Switch on several mods at once, or make your own mode"),
    Submenu("Chaos Roulette", roulettePage)
        .icon(icons::cards)
        .about("A countdown, then something random happens: good, bad or just loud"),
    Submenu("Race & Stunt Maker", racePage)
        .icon(icons::raceFlag)
        .about("Build a track with gates and ramps, then race against your best time"),
    Submenu("Vexx Scripts", scriptsPage).icon(icons::laptop).about("Your own Lua scripts, each with its own page"),
    Submenu("XML files", xmlPage)
        .icon(icons::laptop)
        .about("Load maps, cars and outfits that others made, and save your own to share"),
    Submenu("PC mods (.asi, .dll)", pcModsPage)
        .icon(icons::laptop)
        .about("Mods made for the PC with ViceHook; full use may only work with the PKG version"),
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
    Section("Reset"),
    Action("Everything off", switchAllOff).icon(icons::cross).about("Switches off every mod, also the one-tap modes"),
};

} // namespace

const Feature performanceFeature = {.settings = performanceSettings};

const Page xyralPage = {.title = "Vexx Menu", .items = items};
