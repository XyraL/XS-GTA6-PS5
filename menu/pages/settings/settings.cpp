#include "settings/settings.hpp"

#include "about/about.hpp"
#include "common/update_row.hpp"
#include "style/style.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Section("The menu"),
    Submenu("Customize Menu", customizeMenuPage)
        .icon(icons::brush)
        .about("Themes, colours, fonts, size and place of the menu"),
    Submenu("Hotkeys", hotkeysPage).about("Hold R3 and press another button, without opening the menu"),
    Submenu("Quick wheel", quickWheelPage)
        .about("Up to eight rows of the menu at hand while you play; Triangle on a row puts it there"),
    Toggle("Search with R3", config.search).about("Finds rows by their name, on this page and the pages below it"),
    Toggle("Keyboard of the PS5", config.systemKeyboard)
        .needs(needs<systemKeyboardNeeds>)
        .about("Has every letter, but the game stops while it is open. Off is our own, and you play on"),
    Section("Your mods"),
    Submenu("Active mods", activeModsPage).about("All that is on now, from every page; switch it off here"),
    Action("Disable all mods", switchAllOff)
        .about("Switches off everything that changes the game; the settings of the menu stay"),
    Action("Undo: disable all mods", undoAllOff)
        .about("Switches on again what that switched off, until the game closes"),
    Section("Open menu"),
    Choice("Open menu: left button", config.openLeft, openLeftNames),
    Choice("Open menu: right button", config.openRight, openRightNames),
    Section("Updates"),
    Info("Version", writeUpdate),
    Toggle("Update by itself", config.autoUpdate)
        .about("Loads newer versions from xyralscripts.dev. You keep sending the same file"),
    Section("Vexx"),
    Submenu("About", aboutPage).icon(icons::starWrench),
};

} // namespace

const Page settingsPage = {.title = "Settings Menu", .items = items};
