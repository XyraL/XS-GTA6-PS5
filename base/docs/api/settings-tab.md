# A tab in the game's settings

`settings_tab.hpp`

Rows of the menu in the pause menu of the game, under Settings, where Audio and the others are. The game makes them
itself, so they look and work like its own.

```cpp
bool godMode;
bool tabWanted = true;
int32_t weather;
constexpr const char *weatherNames[] = {"Normal", "Sunny", "Rain", nullptr};

constexpr Item tabItems[] = {
    Section("Cheats"),
    Toggle("God mode", godMode).about("Nothing can hurt you"),
    Section("World"),
    Choice("Weather", weather, weatherNames),
};

const SettingsTab settingsTab = {.title = "My Menu", .items = tabItems, .isWanted = tabWanted};
```

The menu names it in its definition: `{.firstPage = mainPage, .features = features, .settingsTab = &settingsTab}`.

- Only sections, toggles and choices work there, up to `SettingsTab::mostRows` of them. The first one is a section.
- A row that the running version of the game has no offsets for is left out.
- The items can be rows of the pages, copied in the `init` of a feature. After the first frame they have to stay as they
  are.
- Nothing of the menu runs while the game is paused. What the player changed there counts when they go on playing, and
  then `onChange` is called too.
- `settingsTabState()` tells whether this copy of the game can have it, and whether it is there. `writeSettingsTab` puts
  it into words for an `Info`, such as what could not be found.

## How it works

The loader looks for the places in the code of the game, as they are elsewhere in each version: `settings_places.cpp`.
That takes a moment at the start, and `loader.log` tells what it found. Many functions start in the same way, so it
prefers the one that is called with the texts of the game, and the one that asks a setting for its page. When one is
missing or two fit equally well, nothing is changed and there is no tab. A game that hides its code can have none.

Four [hooks](code-hooks.md) do the rest, in `settings_tab.cpp`:

| Place | What happens there |
|---|---|
| The text for a number | gives the texts of the menu too |
| Making a page | notes whether it is the page of the menu |
| Looking at a setting | on that page, is called again for each row of the menu |
| Adding the tabs | adds one more; only once the other three are there |

A row is a copy of a setting that every version has (HDR for a toggle, the HDR brightness for a choice). Its value and
all that the game asks about it, such as its title, belong to the menu.
