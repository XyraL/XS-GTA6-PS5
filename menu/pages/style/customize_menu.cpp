#include "settings/settings.hpp"
#include "style/style.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

namespace {

void useRandomTheme() {
    int32_t themes = 0;
    while (accentNames[themes]) {
        themes++;
    }
    /* Never the one that is there already. */
    const int32_t step = 1 + randomBelow(themes - 1);
    config.theme.accent = (config.theme.accent + step) % themes;
    config.theme.picture = 0;
    for (uint32_t &color : config.theme.colors) {
        color = noColor;
    }
    stopLiveTheme();
}

constexpr Item items[] = {
    Section("Theme"),
    Submenu("Menu looks", menuLooksPage).icon(icons::screen).about("Layout, colours and fonts in one press"),
    Choice("Theme", config.theme.accent, accentNames)
        .icon(icons::brush)
        .about("The first ten have a header picture of their own"),
    Choice("Header", config.theme.picture, headerNames)
        .icon(icons::square)
        .about("The picture at the top: the one of the theme, or always the same"),
    Choice("Live theme", liveTheme, liveThemeNames)
        .icon(icons::bolt)
        .about("Moves the colours of the menu; your own colours come back with Still"),
    Action("Random theme", useRandomTheme).icon(icons::cards).about("Another one each time"),
    Section("Make it yours"),
    Submenu("Colours & Fonts", colorsPage)
        .icon(icons::brush)
        .about("A colour for each part, the fonts, and how much of the game you see through the menu"),
    Submenu("Layout", layoutPage).icon(icons::laptop).about("Size, place and what is shown"),
    Submenu("My looks", myLooksPage)
        .icon(icons::heart)
        .about("Keep up to three looks you made, and switch in one press"),
    Section("Name tag"),
    Toggle("Name tag", showsTag).icon(icons::star).about("A line in a corner while the menu is closed"),
    Action("Write my own text", typeTagText)
        .needs(needs<typingNeeds>)
        .about("Your name instead of the name of the menu; leave it empty to get that back"),
    Choice("Corner", tagCorner, tagCornerNames),
    Toggle("Time", tagHasTime),
    Toggle("Speed", tagHasSpeed).about("How fast your vehicle is"),
};

} // namespace

const Page customizeMenuPage = {.title = "Customize Menu", .items = items};
