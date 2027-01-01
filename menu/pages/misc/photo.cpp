#include "misc/photo.hpp"

#include "animations/animations.hpp"
#include "common/screen_box.hpp"
#include "common/slow_motion.hpp"
#include "misc/film_looks.hpp"
#include "misc/misc.hpp"
#include "self/self.hpp"
#include "world/world.hpp"

using namespace ol;

bool photoMode;
int32_t photoTilt;
int32_t photoZoom;
int32_t photoSpeed;

namespace {

/* Not quite 0, as nobody knows what the game does when its time stands still. */
constexpr float scales[] = {0.02F, 0.25F, 1.0F};
constexpr const char *timeNames[] = {"Stands still", "Slow", "Goes on", nullptr};
static_assert(count(timeNames) == count(scales) + 1, "one name for each");

/* How much of the height each bar takes, for a picture that is wider than the screen. */
constexpr float bars[] = {0.0F, 0.02F, 0.128F};
constexpr const char *barNames[] = {"Off", "1.85 : 1", "2.39 : 1", nullptr};
static_assert(count(barNames) == count(bars) + 1, "one name for each");

int32_t time;
int32_t bar;
bool showsGrid;
bool hidesPlayer;
bool isHidden; /* only in photo mode */

EntitySwitch hiding(isHidden, [](const Entity &player, bool on) { player.setVisible(!on); });

void drawBars() {
    constexpr uint32_t black = 0x000000;
    constexpr int32_t solid = 255;
    const float height = bars[bar];
    if (height > 0.0F) {
        fillBox({.left = 0.0F, .top = 0.0F, .right = 1.0F, .bottom = height}, black, solid);
        fillBox({.left = 0.0F, .top = 1.0F - height, .right = 1.0F, .bottom = 1.0F}, black, solid);
    }
}

void drawGrid() {
    constexpr uint32_t white = 0xFFFFFF;
    constexpr int32_t faint = 90;
    constexpr float thin = 0.0008F;
    constexpr float thirds[] = {1.0F / 3.0F, 2.0F / 3.0F};
    for (const float at : thirds) {
        fillBox({.left = at - thin, .top = 0.0F, .right = at + thin, .bottom = 1.0F}, white, faint);
        fillBox({.left = 0.0F, .top = at - thin, .right = 1.0F, .bottom = at + thin}, white, faint);
    }
}

void frame() {
    isHidden = photoMode && hidesPlayer;
    hiding.update(Player::current());
    if (!photoMode) {
        return;
    }
    slowMotion::useNow(scales[time]);
    if (areKnown(needs<screenBoxNeeds>)) {
        drawBars();
        /* It helps to aim, but must not be on the picture. */
        if (showsGrid && isMenuOpen()) {
            drawGrid();
        }
    }
}

constexpr IntRange tiltRange = {.min = -180, .max = 180, .step = 5, .initial = 0};
constexpr IntRange zoomRange = {.min = 20, .max = 150, .step = 5, .initial = 100};
constexpr IntRange speedRange = {.min = 1, .max = 30, .step = 1, .initial = 6};

void resetCamera() {
    photoTilt = tiltRange.initial;
    photoZoom = zoomRange.initial;
}

void changed(const Item &item) {
    chooseView(item);
    resetCamera();
    if (photoMode) {
        showHelp("Close the menu to fly. ~b~Sticks~s~ move and turn, ~b~R1 / L1~s~ up and down, ~b~L3~s~ fast.");
    }
}

constexpr Setting settings[] = {
    {"photo_time", time, timeNames, 0},
    {"photo_speed", photoSpeed, speedRange},
    {"photo_tilt", photoTilt, tiltRange},
    {"photo_zoom", photoZoom, zoomRange},
};

constexpr const OffsetId *barNeeds = needs<screenBoxNeeds>;

constexpr Item items[] = {
    Toggle("Photo mode", photoMode)
        .icon(icons::cctv)
        .onChange(changed)
        .needs(needs<cameraNeeds, menu::natives::cameraSetRotation, natives::sceneFocus, natives::entityFreeze>)
        .about("A camera to fly with; close the menu and press Create on the controller for the picture"),
    Choice("The world", time, timeNames)
        .withoutPosition()
        .needs(needs<menu::natives::timeScale>)
        .about("Whether people, cars and explosions go on while you look for the picture"),
    Section("Camera"),
    Number("Zoom", photoZoom, zoomRange, "%")
        .needs(needs<menu::addresses::gameCamera, menu::addresses::gameCameraClass, menu::values::gameCameraView>)
        .about("Less brings things closer"),
    Number("Tilt", photoTilt, tiltRange, " deg").about("Turns the picture sideways"),
    Number("Camera speed", photoSpeed, speedRange, " m/s").about("L3 is six times as fast"),
    Action("Straight again", resetCamera).about("No zoom and no tilt"),
    Section("Picture"),
    Choice("Cinema bars", bar, barNames).withoutPosition().needs(barNeeds).about("Black bars above and below"),
    Toggle("Lines to aim with", showsGrid).needs(barNeeds).about("Only while the menu is open, so not on the picture"),
    Toggle("Hide my character", hidesPlayer).needs(needs<natives::entityVisible>).about("Only in photo mode"),
    Section("Make it yours"),
    Submenu("Film looks", filmLooksPage).about("Ready looks for the whole picture, and your own"),
    Submenu("Filters", effectsPage).icon(icons::screen).about("The screen effects of the game"),
    Submenu("Colours and light", picturePage).icon(icons::brush),
    Submenu("Clean picture", cleanPicturePage).about("No dark corners, blur or glow"),
    Submenu("Poses", animationsPage).icon(icons::personSitting).about("Best before you stop the world"),
    Submenu("Weather", weatherPage).icon(icons::umbrella),
    Submenu("Time of day", timePage).icon(icons::clock),
};

} // namespace

const Feature photoFeature = {.settings = settings, .frame = frame};

const Page photoPage = {.title = "Photo Mode", .items = items};
