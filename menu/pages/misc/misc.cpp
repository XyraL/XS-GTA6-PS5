#include "misc/misc.hpp"

#include "common/slow_motion.hpp"
#include "misc/bodycam.hpp"
#include "misc/drone.hpp"
#include "misc/film_looks.hpp"
#include "misc/graphics.hpp"
#include "misc/photo.hpp"

using namespace ol;

namespace {

bool alwaysHud;
int32_t slowMenu;
constexpr const char *slowMenuNames[] = {"Off", "Medium", "Slow", "Very slow", nullptr};
constexpr float slowMenuScales[] = {1.0F, 0.5F, 0.25F, 0.1F};

/* The game's list of who wants to show or hide the HUD, and why. */
struct HudList {
    struct Reason {
        uint32_t name;
        int32_t owners;
    };

    struct Owner {
        uint32_t name;
        uint32_t unknown;
        uint16_t reason; /* its place in the other list */
        uint16_t padding;
    };

    static constexpr uint32_t most = 0x1000;

    uint8_t unknown1[8];
    Reason *reasons;
    uint16_t reasonCount;
    uint8_t unknown2[0x1a];
    uint32_t ownerCount;
    Owner *owners;
    uint8_t unknown3[8];
    uint8_t lock[8];

    /* The place of an owner, or -1. */
    [[nodiscard]] int32_t find(uint32_t name) const {
        for (uint32_t i = 0; i < ownerCount; i++) {
            if (owners[i].name == name) {
                return static_cast<int32_t>(i);
            }
        }
        return -1;
    }

    void remove(int32_t owner) {
        reasons[owners[owner].reason].owners--;
        ownerCount--;
        for (auto i = static_cast<uint32_t>(owner); i < ownerCount; i++) {
            owners[i] = owners[i + 1];
        }
    }
};

static_assert(offsetof(HudList, ownerCount) == 0x2c, "the list must match the game");
static_assert(offsetof(HudList, owners) == 0x30, "the list must match the game");
static_assert(offsetof(HudList, lock) == 0x40, "the list must match the game");

/* Returns false when the game is not ready for it. */
bool showHud(bool on) {
    constexpr uint32_t ourName = 0x4f4c4d55; /* anything that nobody else uses */
    constexpr uint32_t showReason = 0x1e98871d;
    using Lock = void(void *lock);
    using AddReason = void(HudList * list, uint32_t owner, uint32_t reason, int32_t unused);
    auto *const list = reinterpret_cast<HudList *>(memory::readPointer(menu::addresses::hudReasons.get()));
    auto *const enter = addresses::lockEnter.function<Lock>();
    auto *const leave = addresses::lockLeave.function<Lock>();
    auto *const add = menu::addresses::hudAddReason.function<AddReason>();
    if (!list || !enter || !leave || !add || list->ownerCount > HudList::most) {
        return false;
    }
    enter(list->lock);
    const int32_t own = list->find(ourName);
    if (own >= 0 && !on) {
        list->remove(own);
    }
    leave(list->lock);
    if (own < 0 && on) {
        add(list, ourName, showReason, 0);
    }
    return true;
}

/* The game clears its list now and then. */
void updateHud() {
    constexpr uint32_t checkFrames = 60;
    static bool applied;
    const bool isTime = alwaysHud && isTick(checkFrames);
    if ((alwaysHud != applied || isTime) && showHud(alwaysHud)) {
        applied = alwaysHud;
    }
}

void frame() {
    updateHud();
    if (isMenuOpen() || isQuickWheelOpen()) {
        slowMotion::useNow(slowMenuScales[slowMenu]);
    }
}

constexpr Setting settings[] = {
    {"always_show_hud", alwaysHud, false},
    {"slow_menu", slowMenu, slowMenuNames, 0},
};

constexpr Item items[] = {
    Section("Cameras"),
    Submenu("Bodycam", bodycamPage)
        .icon(icons::cctv)
        .about("The picture of a police camera, with date, time and badge"),
    Submenu("Photo Mode", photoPage).icon(icons::square).about("Stop the world and fly around with a camera"),
    Submenu("FPV & attack drone", dronePage)
        .icon(icons::helicopter)
        .about("Fly a drone yourself, drop bombs or crash it into something"),
    Submenu("Player Camera", playerCameraPage)
        .icon(icons::person)
        .about("First person, field of view and the driving camera"),
    Submenu("Camera", cameraPage).about("Free cam, top-down cam and a camera that circles around you"),
    Choice("Camera shake", cameraShake::kind, cameraShake::names)
        .onChange(cameraShake::stop)
        .needs(needs<cameraShake::needed>),
    Number("Shake amount", cameraShake::amount, cameraShake::amountRange)
        .onChange(cameraShake::stop)
        .needs(needs<cameraShake::needed>)
        .about("For Camera shake"),
    Section("Picture"),
    Submenu("Frame Rate & Graphics", graphicsPage)
        .icon(icons::engine)
        .about("60 FPS, and what the game may leave out to reach it"),
    Submenu("Film Looks", filmLooksPage).icon(icons::brush).about("Ready looks for the picture, and your own to share"),
    Submenu("Effects Menu", picturePage).about("Colours, light and sharpness of the picture"),
    Submenu("Screen Effects", effectsPage).icon(icons::screen),
    Submenu("Clean Picture", cleanPicturePage).about("Takes away what the game puts over the picture"),
    Section("HUD & map"),
    Toggle("Always show HUD", alwaysHud)
        .needs(needs<menu::addresses::hudReasons, menu::addresses::hudAddReason, addresses::lockEnter,
                     addresses::lockLeave>)
        .about("The map and the rest stay on the screen when the game would hide them"),
    Submenu("Overlay Menu", overlayPage)
        .icon(icons::screen)
        .about("Frame rate, temperatures and police status on the screen"),
    Submenu("Map Menu", mapPage).icon(icons::pin),
    Submenu("ESP Menu", espPage).icon(icons::people).about("Marks people and vehicles around you, also behind walls"),
    Section("While the menu is open"),
    Choice("Slow motion while menu is open", slowMenu, slowMenuNames)
        .needs(needs<menu::natives::timeScale>)
        .about("The game runs slower as long as you see the menu"),
};

constexpr Item missionItems[] = {
    Toggle("QTE assist (buttons & sticks)", quickEventAssist)
        .needs(needs<quickEventNeeds>)
        .about("Presses the buttons for you when a scene asks for them"),
    Toggle("Skip cutscenes", skipsScenes)
        .needs(needs<skipSceneNeeds>)
        .about("Holds the skip button for you; the few that the game will not skip play on"),
    Submenu("All missions", missionsPage).icon(icons::trophy).about("Go to the start of each one, or play it again"),
};

} // namespace

const Feature miscFeature = {.settings = settings, .frame = frame};

const Page miscPage = {.title = "Camera & HUD Menu", .items = items};
const Page missionsMenuPage = {.title = "Missions Menu", .items = missionItems};
