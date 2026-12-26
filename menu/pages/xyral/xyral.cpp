#include "xyral/xyral.hpp"

#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr int32_t finaleRockets = 24;

constexpr Item items[] = {
    Submenu("One-tap modes", modesPage).icon(icons::bolt).about("Switch on several mods at once"),
    Submenu("Chaos Roulette", roulettePage)
        .icon(icons::cards)
        .about("A countdown, then something random happens: good, bad or just loud"),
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

const Page xyralPage = {.title = "XyraL Menu", .items = items};
