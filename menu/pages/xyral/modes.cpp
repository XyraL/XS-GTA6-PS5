#include "xyral/xyral.hpp"

using namespace ol;

namespace {

constexpr int32_t mostLevels = 8; /* of pages; some lead back to others */
constexpr int32_t mostMods = 32;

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

constexpr const char *ghost[] = {
    "invisible", "incognito",        "police_ignore",   "crimes_add_no_stars",
    "mute_pain", "infinite_stamina", "infinite_breath",
};
constexpr const char *stuntDriver[] = {
    "vehicle_god_mode", "vehicle_jump", "seatbelt", "auto_flip", "nitro", "endless_nitro", "no_speed_cap",
};

constexpr Mode untouchableMode = {.name = "Untouchable", .keys = untouchable};
constexpr Mode gunMode = {.name = "Gun show", .keys = gunShow};
constexpr Mode racerMode = {.name = "Street racer", .keys = racer};
constexpr Mode heroMode = {.name = "Superhero", .keys = hero};
constexpr Mode ghostMode = {.name = "Ghost", .keys = ghost};
constexpr Mode stuntMode = {.name = "Stunt driver", .keys = stuntDriver};

/* The mods of the player's own mode, by the hashes of the keys of their settings. */
uint32_t ownKeys[mostMods];

bool *toggles[mostMods];
int32_t toggleCount;

void addToggle(const Setting &setting) {
    if (setting.toggle() && toggleCount < mostMods) {
        toggles[toggleCount++] = setting.toggle();
    }
}

template <typename Function> void eachSetting(Function function) {
    for (const Feature *feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            function(setting);
        }
    }
}

void findToggles(const Mode &mode) {
    toggleCount = 0;
    for (const char *key : mode.keys) {
        eachSetting([key](const Setting &setting) {
            if (sameText(setting.key(), key)) {
                addToggle(setting);
            }
        });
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

/* Switches on what was found. */
void startFound(const char *name) {
    switchOn(menuDefinition.firstPage, 1);
    int32_t on = 0;
    for (int32_t i = 0; i < toggleCount; i++) {
        on += *toggles[i] ? 1 : 0;
    }
    char text[96];
    showHelp(TextWriter(text).append("~b~", name, "~s~: ", on, " of ", toggleCount, " mods are on.").text());
}

void start(const Item &item) {
    const auto &mode = item.context<Mode>();
    findToggles(mode);
    startFound(mode.name);
}

/* --- The player's own mode ------------------------------------------------------------------- */

/* What is on, without the switches that are on at first: those are about how something works. */
void keepOwn() {
    int32_t used = 0;
    uint32_t keys[mostMods] = {};
    eachSetting([&used, &keys](const Setting &setting) {
        if (setting.toggle() && *setting.toggle() && !setting.isOnAtFirst() && used < mostMods) {
            keys[used++] = textKeyOf(setting.key());
        }
    });
    if (used == 0) {
        showHelp("Switch on some mods first, then press this again.");
        return;
    }
    for (int32_t i = 0; i < mostMods; i++) {
        ownKeys[i] = keys[i];
    }
    char text[64];
    showHelp(TextWriter(text).append("~b~My mode~s~ has ", used, used == 1 ? " mod now." : " mods now.").text());
}

void startOwn() {
    toggleCount = 0;
    for (const uint32_t key : ownKeys) {
        eachSetting([key](const Setting &setting) {
            if (key != 0 && textKeyOf(setting.key()) == key) {
                addToggle(setting);
            }
        });
    }
    if (toggleCount == 0) {
        showHelp("Keep the mods that are on first.");
        return;
    }
    startFound("My mode");
}

constexpr Setting settings[] = {
    {"my_mode", ownKeys},
};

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
    Action("Ghost", start)
        .with(&ghostMode)
        .icon(icons::mask)
        .about("Invisible, ignored by people and the police, and quiet"),
    Action("Stunt driver", start)
        .with(&stuntMode)
        .icon(icons::carSport)
        .about("A car that jumps, lands on its wheels and never breaks, with endless nitro"),
    Section("My mode"),
    Action("Start my mode", startOwn).icon(icons::heart).about("Switches on all that you kept"),
    Action("Keep what is on now", keepOwn)
        .icon(icons::heartPlain)
        .about("Switch on the mods you like, then press this once; it replaces the last one"),
};

} // namespace

const Page modesPage = {.title = "One-tap Modes", .items = items};
const Feature modesFeature = {.settings = settings};
