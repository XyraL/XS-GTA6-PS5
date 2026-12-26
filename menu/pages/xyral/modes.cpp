#include "xyral/xyral.hpp"

using namespace ol;

namespace {

constexpr int32_t mostLevels = 8; /* of pages; some lead back to others */
constexpr int32_t mostMods = 8;

/* The mods of a mode, by the keys of their settings. */
struct Mode {
    const char *name;
    List<const char *const> keys;
};

constexpr const char *untouchable[] = {
    "god_mode", "vehicle_god_mode", "never_wanted", "infinite_stamina", "infinite_breath", "no_ragdoll", "seatbelt",
};
constexpr const char *gunShow[] = {
    "infinite_ammo", "no_reload", "no_recoil", "no_sway", "rapid_fire",
};
constexpr const char *racer[] = {
    "vehicle_god_mode", "nitro", "endless_nitro", "max_performance", "infinite_fuel", "bulletproof_tyres", "auto_flip",
};
constexpr const char *hero[] = {
    "god_mode", "super_jump", "super_run", "super_punch", "infinite_stamina", "no_ragdoll",
};

constexpr Mode untouchableMode = {.name = "Untouchable", .keys = untouchable};
constexpr Mode gunMode = {.name = "Gun show", .keys = gunShow};
constexpr Mode racerMode = {.name = "Street racer", .keys = racer};
constexpr Mode heroMode = {.name = "Superhero", .keys = hero};

bool *toggles[mostMods];
int32_t toggleCount;

void findToggles(const Mode &mode) {
    toggleCount = 0;
    for (const char *key : mode.keys) {
        for (const Feature *feature : menuDefinition.features) {
            for (const Setting &setting : feature->settings) {
                if (setting.toggle() && sameText(setting.key(), key) && toggleCount < mostMods) {
                    toggles[toggleCount++] = setting.toggle();
                }
            }
        }
    }
}

/* The way the user would do it, so that the row does what belongs to it. One that this game version does not have stays
 * off. */
void switchOn(const Page &page, int32_t level) {
    for (const Item &item : page.items) {
        if (item.kind() == ItemKind::Submenu && level < mostLevels) {
            switchOn(item.page(), level + 1);
        }
        if (item.kind() != ItemKind::Toggle || item.toggle() || !item.isAvailable()) {
            continue;
        }
        for (int32_t i = 0; i < toggleCount; i++) {
            if (toggles[i] == &item.toggle()) {
                item.toggle() = true;
                item.changeFunction()(item);
            }
        }
    }
}

void start(const Item &item) {
    const auto &mode = item.context<Mode>();
    findToggles(mode);
    switchOn(menuDefinition.firstPage, 1);
    int32_t on = 0;
    for (int32_t i = 0; i < toggleCount; i++) {
        on += *toggles[i] ? 1 : 0;
    }
    char text[96];
    showHelp(TextWriter(text).append("~b~", mode.name, "~s~: ", on, " of ", mode.keys.size(), " mods are on.").text());
}

constexpr Item items[] = {
    Action("Untouchable", start)
        .with(&untouchableMode)
        .icon(icons::heart)
        .about("God mode for you and your car, never wanted, endless stamina and breath, no falling over"),
    Action("Gun show", start)
        .with(&gunMode)
        .icon(icons::gun)
        .about("Infinite ammo, no reload, no recoil, no sway and rapid fire"),
    Action("Street racer", start)
        .with(&racerMode)
        .icon(icons::raceFlag)
        .about("A car that takes everything, with endless nitro, fuel and the best performance"),
    Action("Superhero", start)
        .with(&heroMode)
        .icon(icons::star)
        .about("God mode, super jump, super run, super punch and endless stamina"),
};

} // namespace

const Page modesPage = {.title = "One-tap Modes", .items = items};
