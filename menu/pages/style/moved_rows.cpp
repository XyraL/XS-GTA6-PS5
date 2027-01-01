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

constexpr const char *mainPage = "Main Menu";
constexpr const char *vexxPage = "Vexx Menu";
constexpr const char *selfMenu = "Self Menu";
constexpr const char *vehiclesPage = "Vehicles Menu";
constexpr const char *weaponsPage = "Weapons Menu";
constexpr const char *policeMenu = "Police Menu";
constexpr const char *peopleMenu = "People & Objects Menu";
constexpr const char *worldMenu = "World Menu";
constexpr const char *cameraMenu = "Camera & HUD Menu";
constexpr const char *settingsMenu = "Settings Menu";
constexpr const char *customizePage = "Customize Menu";
constexpr const char *missionsMenu = "Missions Menu";

/* The first one that fits counts. */
/* clang-format off */
constexpr Move moves[] = {
    /* the tabs */
    {.page = mainPage, .row = "XyraL Menu", .newPage = mainPage, .newRow = "Vexx Menu"},
    {.page = mainPage, .row = "Misc Menu", .newPage = mainPage, .newRow = "Camera & HUD Menu"},
    {.page = mainPage, .row = "HUD & Camera Menu", .newPage = mainPage, .newRow = "Camera & HUD Menu"},
    {.page = mainPage, .row = "Vehicle Menu", .newPage = mainPage, .newRow = "Vehicles Menu"},
    {.page = mainPage, .row = "Weapon Menu", .newPage = mainPage, .newRow = "Weapons Menu"},
    {.page = mainPage, .row = "Wanted Level Menu", .newPage = mainPage, .newRow = "Police Menu"},
    {.page = mainPage, .row = "Vexx Scripts", .newPage = vexxPage},
    {.page = mainPage, .row = "Particles Menu", .newPage = worldMenu},
    {.page = mainPage, .row = "Missions & Radio Menu", .newPage = worldMenu, .newRow = "Missions Menu"},
    {.page = mainPage, .row = "Stats Menu", .newPage = selfMenu},
    {.page = mainPage, .row = "Animations Menu", .newPage = selfMenu},
    {.page = mainPage, .row = "Bodyguard Menu", .newPage = peopleMenu},
    {.page = mainPage, .row = "Object Spooner Menu", .newPage = peopleMenu},
    {.page = mainPage, .row = "Customize Menu", .newPage = settingsMenu},
    {.page = mainPage, .row = "About", .newPage = settingsMenu},

    /* Vexx */
    {.page = "XyraL Menu", .row = "Menu looks", .newPage = customizePage},
    {.page = "XyraL Menu", .row = "Live theme", .newPage = customizePage},
    {.page = "XyraL Menu", .row = "XyraL tag", .newPage = customizePage, .newRow = "Name tag"},
    {.page = "XyraL Menu", .row = "Natural disasters", .newPage = worldMenu},
    {.page = "XyraL Menu", .row = "FPV & attack drone", .newPage = cameraMenu},
    {.page = "XyraL Menu", .row = "Photo Mode", .newPage = cameraMenu},
    {.page = vexxPage, .row = "Natural disasters", .newPage = worldMenu},
    {.page = vexxPage, .row = "FPV & attack drone", .newPage = cameraMenu},
    {.page = vexxPage, .row = "Photo Mode", .newPage = cameraMenu},
    {.page = vexxPage, .row = "Multiplayer (LAN)", .newPage = mainPage, .newRow = "LINK"},
    {.page = "Multiplayer", .row = nullptr, .newPage = "LINK"},
    {.page = "XyraL Menu", .row = nullptr, .newPage = vexxPage},

    /* settings */
    {.page = settingsMenu, .row = "Menu looks", .newPage = customizePage},
    {.page = settingsMenu, .row = "Theme", .newPage = customizePage},
    {.page = settingsMenu, .row = "Colours & Fonts", .newPage = customizePage},
    {.page = settingsMenu, .row = "Layout", .newPage = customizePage},

    /* camera, HUD, missions and radio */
    {.page = "Misc Menu", .row = "Radio Menu", .newPage = vehiclesPage},
    {.page = "Misc Menu", .row = "Missions", .newPage = missionsMenu, .newRow = "All missions"},
    {.page = "Missions & Radio Menu", .row = "Radio Menu", .newPage = vehiclesPage},
    {.page = "Missions & Radio Menu", .row = "Missions", .newPage = missionsMenu, .newRow = "All missions"},
    {.page = "Misc Menu", .row = "QTE assist (buttons & sticks)", .newPage = missionsMenu},
    {.page = "Missions & Radio Menu", .row = nullptr, .newPage = missionsMenu},
    {.page = "Misc Menu", .row = "Inspector Menu", .newPage = peopleMenu},
    {.page = "Misc Menu", .row = "View & Camera", .newPage = cameraMenu, .newRow = "Player Camera"},
    {.page = "Misc Menu", .row = nullptr, .newPage = cameraMenu},
    {.page = "HUD & Camera Menu", .row = "Inspector Menu", .newPage = peopleMenu},
    {.page = "HUD & Camera Menu", .row = "View & Camera", .newPage = cameraMenu, .newRow = "Player Camera"},
    {.page = "HUD & Camera Menu", .row = nullptr, .newPage = cameraMenu},
    {.page = "View & Camera", .row = nullptr, .newPage = cameraMenu},
    {.page = "Camera", .row = "FPV & attack drone", .newPage = cameraMenu},

    /* police */
    {.page = "Vexx PD", .row = "Police vehicles", .newPage = policeMenu},
    {.page = "Wanted Level Menu", .row = nullptr, .newPage = policeMenu},

    /* vehicles */
    {.page = "Vehicle Menu", .row = "Plate text", .newPage = "Plates"},
    {.page = "Vehicle Menu", .row = "Write my own plate", .newPage = "Plates"},
    {.page = "Vehicle Menu", .row = "Random plate", .newPage = "Plates"},
    {.page = "Vehicle Menu", .row = "Make this my personal vehicle", .newPage = "Personal vehicle"},
    {.page = "Vehicle Menu", .row = "Bring my personal vehicle", .newPage = "Personal vehicle"},
    {.page = "Vehicle Menu", .row = "Forget my personal vehicle", .newPage = "Personal vehicle"},
    {.page = "Vehicle Menu", .row = "Max out nearby cars (chrome)", .newPage = "Extras"},
    {.page = "Vehicle Menu", .row = "Fly a UFO", .newPage = "Extras"},
    {.page = "Vehicle Menu", .row = "Disguise my vehicle", .newPage = "Extras"},
    {.page = "Vehicle Menu", .row = "Disguise height (cm)", .newPage = "Extras"},
    {.page = "Vehicle Menu", .row = nullptr, .newPage = vehiclesPage},
    {.page = "Extras", .row = "Drift mode (low tyre grip)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Hydraulics (L1 + stick)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Trick (in a car, X runs it)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "R1 stunt (hold R1)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Spin", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Instant stop (L2+X)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Speed limiter (km/h, 0 = off)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Auto-drive to waypoint (driver)", .newPage = "Stunts & tricks"},
    {.page = "Extras", .row = "Car weapons (hold R3)", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Collision bomb", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Car on fire", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Kill engine", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Empty fuel", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Burst tyres", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Destroy body", .newPage = "Car weapons & damage"},
    {.page = "Extras", .row = "Explode vehicle", .newPage = "Car weapons & damage"},

    /* weapons */
    {.page = "Weapon Menu", .row = nullptr, .newPage = weaponsPage},

    /* people */
    {.page = "Bodyguard Menu", .row = "Convoy", .newPage = peopleMenu},
    {.page = "Bodyguard Menu", .row = "Chauffeur", .newPage = peopleMenu},
    {.page = "Bodyguard Menu", .row = "Companions", .newPage = peopleMenu},
    {.page = "Bodyguard Menu", .row = "Other peds", .newPage = peopleMenu},
    {.page = "Bodyguard Menu", .row = "Player actions", .newPage = selfMenu},
    {.page = "Bodyguard Menu", .row = "Delete all bodyguards", .newPage = "Manage guards"},
    {.page = "Bodyguard Menu", .row = "Guard to delete", .newPage = "Manage guards"},
    {.page = "Bodyguard Menu", .row = "Delete this guard", .newPage = "Manage guards"},
    {.page = "Bodyguard Menu", .row = "Kill all bodyguards", .newPage = "Manage guards"},
    {.page = "Bodyguard Menu", .row = "Send away", .newPage = "Manage guards"},
    {.page = "Bodyguard Menu", .row = "Delete", .newPage = "Manage guards"},

    /* world */
    {.page = worldMenu, .row = "Chaos & Zombies", .newPage = worldMenu, .newRow = "Chaos & Gore"},
    {.page = "Chaos & Zombies", .row = "Purge night", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "They come for me too", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "They bring weapons", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "The city goes dark", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "Zombie mode", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "Zombies", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "Spawn speed", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = "Difficulty", .newPage = "Zombies & Purge"},
    {.page = "Chaos & Zombies", .row = nullptr, .newPage = "Chaos & Gore"},
};
/* clang-format on */

constexpr int32_t mostNumbers = 32;

/* Two numbers for each row: one for its page and one for its label. Returns whether there was something to change. */
bool move(uint32_t (&numbers)[mostNumbers]) {
    bool isChanged = false;
    for (int32_t i = 0; i + 1 < mostNumbers; i += 2) {
        for (const Move &each : moves) {
            const bool isIt =
                numbers[i] == textKeyOf(each.page) && (!each.row || numbers[i + 1] == textKeyOf(each.row));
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
