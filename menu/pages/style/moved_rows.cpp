#include "ol/quick_wheel.hpp"
#include "style/style.hpp"

using namespace ol;

namespace {

/* A row that moved. The wheel knows a row by the title of its page and its label. */
struct Move {
    const char *page;
    const char *row; /* nullptr for all others of the page */
    const char *newPage;
    const char *newRow = nullptr; /* nullptr for the same label */
};

constexpr const char *hudPage = "HUD & Camera Menu";
constexpr const char *missionsPage = "Missions & Radio Menu";
constexpr const char *customizePage = "Customize Menu";

/* The first one that fits counts. */
constexpr Move moves[] = {
    {.page = "Main Menu", .row = "XyraL Menu", .newPage = "Main Menu", .newRow = "Vexx Menu"},
    {.page = "Main Menu", .row = "Misc Menu", .newPage = "Main Menu", .newRow = hudPage},
    {.page = "Main Menu", .row = "Particles Menu", .newPage = "World Menu"},
    {.page = "XyraL Menu", .row = "Menu looks", .newPage = customizePage},
    {.page = "XyraL Menu", .row = "Live theme", .newPage = customizePage},
    {.page = "XyraL Menu", .row = "XyraL tag", .newPage = customizePage, .newRow = "Name tag"},
    {.page = "XyraL Menu", .row = nullptr, .newPage = "Vexx Menu"},
    {.page = "Settings Menu", .row = "Menu looks", .newPage = customizePage},
    {.page = "Settings Menu", .row = "Theme", .newPage = customizePage},
    {.page = "Settings Menu", .row = "Colours & Fonts", .newPage = customizePage},
    {.page = "Settings Menu", .row = "Layout", .newPage = customizePage},
    {.page = "Misc Menu", .row = "QTE assist (buttons & sticks)", .newPage = missionsPage},
    {.page = "Misc Menu", .row = "Radio Menu", .newPage = missionsPage},
    {.page = "Misc Menu", .row = "Missions", .newPage = missionsPage},
    {.page = "Misc Menu", .row = nullptr, .newPage = hudPage},
};

constexpr int32_t mostNumbers = 32;

/* Two numbers for each row: one for its page and one for its label. Returns whether there was something to change. */
bool move(uint32_t (&numbers)[mostNumbers]) {
    bool isChanged = false;
    for (int32_t i = 0; i + 1 < mostNumbers; i += 2) {
        for (const Move &each : moves) {
            const bool isIt = numbers[i] == textKeyOf(each.page) &&
                              (!each.row || numbers[i + 1] == textKeyOf(each.row));
            if (!isIt) {
                continue;
            }
            numbers[i] = textKeyOf(each.newPage);
            numbers[i + 1] = each.newRow ? textKeyOf(each.newRow) : numbers[i + 1];
            isChanged = true;
            break;
        }
    }
    return isChanged;
}

/* The settings are there by now, and nothing was shown yet. */
void init() {
    static uint32_t numbers[mostNumbers];
    char text[(mostNumbers * 8) + 1];
    const Setting copy("quick_wheel", numbers);
    for (const Setting &setting : quickWheelFeature.settings) {
        if (!sameText(setting.key(), copy.key())) {
            continue;
        }
        TextWriter before(text);
        setting.write(before);
        copy.read(before.text(), before.length());
        if (move(numbers)) {
            TextWriter after(text);
            copy.write(after);
            setting.read(after.text(), after.length());
        }
    }
}

} // namespace

const Feature movedRowsFeature = {.init = init};
