#pragma once

#include "ol/menu.hpp"

/*
 * A tab with rows of the menu in the game's own settings, beside Audio and the others in the pause menu:
 *
 *     constexpr Item tabItems[] = {
 *         Section("Cheats"),
 *         Toggle("God mode", godMode).about("Nothing can hurt you"),
 *         Choice("Weather", weather, weatherNames),
 *     };
 *     const SettingsTab tab = {.title = "My Menu", .items = tabItems, .isWanted = isTabWanted};
 *     const MenuDefinition menuDefinition = {.firstPage = mainPage, .features = features, .settingsTab = &tab};
 *
 * The game makes the rows itself, so they look and work like its own. It only does so in a copy of the game whose code
 * can be read. Nothing runs while the game is paused, so a change counts when the player goes on playing.
 */

namespace ol {

struct SettingsTab {
    static constexpr int32_t mostRows = 24;

    const char *title;

    /* Sections, toggles and choices; the first one is a section. They may be filled in until the first frame is over,
     * and stay as they are after that. A row that the running version of the game has no offsets for is left out. */
    List<const Item> items;

    /* The tab only comes while this is on. */
    const bool &isWanted;
};

enum class SettingsTabState : uint8_t {
    Impossible, /* in this copy of the game */
    Off,
    Ready, /* it comes the next time that the player opens the settings */
};

SettingsTabState settingsTabState();

/* Tells it in a few words, for an Info: what is missing, or how often the game showed it. */
void writeSettingsTab(TextWriter &out);

} // namespace ol
