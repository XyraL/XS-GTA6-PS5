#include "settings/game_tab.hpp"

#include "misc/graphics.hpp"
#include "misc/misc.hpp"
#include "self/self.hpp"
#include "wanted/wanted.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

bool gameTabWanted;

namespace {

/* A row of the menu, or a heading when it has no page. */
struct TabRow {
    const Page *page;
    const char *row;
    const char *name = nullptr; /* another one for the tab, or nullptr */
};

// NOLINTBEGIN(modernize-use-designated-initializers): a table in the order of TabRow
const TabRow tabRows[] = {
    {nullptr, "Frame rate"},
    {&graphicsPage, "60 FPS"},
    {&graphicsPage, "Picture size"},
    {&graphicsPage, "Shadows"},
    {&graphicsPage, "Reflections"},
    {&graphicsPage, "Fog & light beams"},
    {&graphicsPage, "Draw distance"},
    {nullptr, "Clean picture"},
    {&cleanPicturePage, "No motion blur"},
    {&cleanPicturePage, "No depth of field"},
    {&cleanPicturePage, "No bloom"},
    {&cleanPicturePage, "No lens flare"},
    {&cleanPicturePage, "No vignette"},
    {nullptr, "On the screen"},
    {&overlayPage, "FPS", "Show FPS"},
    {&overlayPage, "GPU temperature (whole chip)", "Show PS5 temperature"},
    {&miscPage, "Always show HUD"},
    {nullptr, "While you play"},
    {&missionsMenuPage, "Skip cutscenes"},
    {&missionsMenuPage, "QTE assist (buttons & sticks)", "QTE assist"},
    {&selfPage, "God mode"},
    {&wantedPage, "Never wanted"},
    {&weaponPage, "Infinite ammo"},
};
// NOLINTEND(modernize-use-designated-initializers)

Item items[count(tabRows)];
static_assert(count(tabRows) <= SettingsTab::mostRows);

const Item *findRow(const TabRow &wanted) {
    for (const Item &item : wanted.page->items) {
        if (sameText(item.label(), wanted.row)) {
            return &item;
        }
    }
    return nullptr;
}

void init() {
    for (int32_t i = 0; i < count(tabRows); i++) {
        const TabRow &row = tabRows[i];
        const Item *const item = row.page ? findRow(row) : nullptr;
        items[i] = item ? item->named(row.name ? row.name : row.row) : Section(row.row);
    }
}

constexpr Setting settings[] = {
    {"settings_tab", gameTabWanted, true},
};

} // namespace

const Feature gameTabFeature = {.settings = settings, .init = init};

const SettingsTab gameTab = {.title = "Vexx", .items = items, .isWanted = gameTabWanted};
