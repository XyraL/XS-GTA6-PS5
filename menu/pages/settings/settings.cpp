#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Submenu("Hotkeys", hotkeysPage).about("Hold R3 and press another button, without opening the menu"),
    Submenu("Quick wheel", quickWheelPage)
        .about("Up to eight rows of the menu at hand while you play; Triangle on a row puts it there"),
    Toggle("Search with R3", config.search)
        .needs(needs<typingNeeds>)
        .about("Finds rows by their name, on this page and the pages below it"),
    Action("Disable all mods", switchAllOff)
        .about("Switches off everything that changes the game; the settings of the menu stay"),
    Action("Undo: disable all mods", undoAllOff)
        .about("Switches on again what that switched off, until the game closes"),
    Submenu("Active mods", activeModsPage).about("All that is on now, from every page; switch it off here"),
    Section("Open menu"),
    Choice("Open menu: left button", config.openLeft, openLeftNames),
    Choice("Open menu: right button", config.openRight, openRightNames),
};

} // namespace

const Page settingsPage = {.title = "Settings Menu", .items = items};
