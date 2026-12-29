#include "misc/bodycam.hpp"

#include "common/screen_box.hpp"
#include "misc/drone.hpp"
#include "misc/misc.hpp"
#include "misc/photo.hpp"
#include "originals/originals.hpp"
#include "vehicle/speedometer.hpp"
#include "vehicle/vehicle.hpp"

#include "ol/box.hpp"

using namespace ol;

namespace bodycam {

namespace {

bool isOn;
bool isCheap;
int32_t inVehicles;
int32_t spot;
int32_t fieldOfView; /* degrees */
int32_t lensChoice;
int32_t lensAmount; /* percent */
int32_t bodyAmount; /* percent */
int32_t shakeAmount;
int32_t corner;
int32_t clock;
int32_t badge;
int32_t ahead;  /* these four in centimetres */
int32_t higher;
int32_t dashAhead;
int32_t dashHigher;

CameraMount shown; /* in this frame */
bool isDash;
int32_t metresAway; /* from its place to the game's own camera; another thread writes it */

constexpr float centimetre = 0.01F;

/* --- Where the camera sits --------------------------------------------------------------------- */

constexpr const char *vehicleNames[] = {"Bodycam", "Dashcam", "Normal camera", nullptr};
enum InVehicle : uint8_t { Body, Dash, Normal };

constexpr const char *spotNames[] = {"Chest", "Shoulder", "Helmet", nullptr};
enum Spot : uint8_t { Chest, Shoulder, Helmet };

/* Along the axes of the person, from their middle. Returns false when they do not have it, as most animals. */
bool findOwnBone(const Entity &person, uint32_t name, Vec3 &place) {
    const auto number = natives::entityBone.call<int32_t>(person, name);
    if (number < 0) {
        return false;
    }
    place = menu::natives::entityBonePosition.call<Vec3>(person, number);
    place.w = 0.0F;
    return true;
}

Vec3 placeOnBody(const Entity &person) {
    constexpr uint32_t head = textKeyOf("SKEL_Head");
    constexpr uint32_t neck = textKeyOf("SKEL_Neck_1");
    constexpr uint32_t pelvis = textKeyOf("SKEL_Pelvis");
    constexpr uint32_t arm = textKeyOf("SKEL_R_UpperArm");
    constexpr Vec3 usual = {.z = 0.35F};       /* metres above the middle */
    constexpr Vec3 onShoulder = {.z = 0.1F};   /* above the joint */
    constexpr Vec3 onHelmet = {.z = 0.16F};    /* above where the head turns */
    constexpr float chestPart = 0.7F;          /* of the way from the pelvis to the neck */
    Vec3 upper;
    Vec3 lower;
    if (spot == Helmet && findOwnBone(person, head, upper)) {
        return upper + onHelmet;
    }
    if (spot == Shoulder && findOwnBone(person, arm, upper)) {
        return upper + onShoulder;
    }
    if (findOwnBone(person, neck, upper) && findOwnBone(person, pelvis, lower)) {
        return lower + ((upper - lower) * chestPart);
    }
    return usual;
}

/* Every step moves the chest. This takes away a part of that. */
class Steadier {
  public:
    void reset() { isStarted_ = false; }

    Vec3 update(const Vec3 &place) {
        constexpr float perSecond = 4.0F;
        constexpr float farthest = 0.6F; /* metres; more is another pose, such as in a car */
        if (!isStarted_ || place.distance(steady_) > farthest) {
            steady_ = place;
            isStarted_ = true;
        }
        steady_ += (place - steady_) * clamp(frameSeconds() * perSecond, 0.0F, 1.0F);
        return steady_ + ((place - steady_) * (static_cast<float>(bodyAmount) / 100.0F));
    }

  private:
    Vec3 steady_;
    bool isStarted_ = false;
};

Steadier steadier;

/* Behind the windscreen, from the middle of the vehicle. Bikes, boats and aircraft have none. */
bool hasDash(const Vehicle &vehicle) {
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    return info && info->kind != VehicleKind::Motorcycle && originals::isRoadVehicle(vehicle);
}

Vec3 placeOnDash(const Vehicle &vehicle) {
    constexpr Vec3 inCar = {.y = 0.95F, .z = 0.62F}; /* metres */
    constexpr Vec3 inTruck = {.y = 3.2F, .z = 1.2F};
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    const bool isBig = info && (info->kind == VehicleKind::Truck || info->kind == VehicleKind::Service);
    const Vec3 own = {.y = static_cast<float>(dashAhead) * centimetre, .z = static_cast<float>(dashHigher) * centimetre};
    return (isBig ? inTruck : inCar) + own;
}

CameraMount findMount(const Player &player) {
    const Vehicle vehicle = player.vehicle();
    CameraMount found = {.fieldOfView = static_cast<float>(fieldOfView), .since = clockMicroseconds()};
    isDash = vehicle && inVehicles == Dash && hasDash(vehicle);
    if (vehicle && inVehicles == Normal) {
        return {};
    }
    if (isDash) {
        steadier.reset();
        found.object = vehicle.object();
        found.place = placeOnDash(vehicle);
        return found;
    }
    found.object = player.object();
    found.place = steadier.update(placeOnBody(player)) + Vec3{.z = static_cast<float>(higher) * centimetre};
    found.ahead = static_cast<float>(ahead) * centimetre;
    return found;
}

/* A scene, a drone and the other cameras show their own picture. */
bool mayShow(const Player &player) {
    return isOn && player && !photoMode && !drone::isOn && menu::natives::gameCameraShown.call<bool>();
}

/* --- What the lens looks like ------------------------------------------------------------------- */

constexpr const char *lensNames[] = {"None", "Security camera", "Tiny camera", "Drone", "Peephole", nullptr};
constexpr uint32_t lenses[] = {
    0,
    textKeyOf("Equipment_CCTVLens"),
    textKeyOf("Equipment_BugCamLens"),
    textKeyOf("Equipment_DroneLens"),
    textKeyOf("Overlay_DoorPeepHole"),
};
static_assert(count(lensNames) == count(lenses) + 1, "one name for each lens");

/* --- The text ------------------------------------------------------------------------------------ */

constexpr const char *cornerNames[] = {"Off", "Top left", "Top right", "Bottom left", "Bottom right", nullptr};
constexpr const char *clockNames[] = {"Real time", "Game time", nullptr};

struct Corner {
    float x;
    float y;
};

/* On the stage. The lower left one is above the map. */
constexpr Corner corners[] = {{}, {.x = 150.0F, .y = 110.0F}, {.x = 2960.0F, .y = 110.0F}, {.x = 150.0F, .y = 1290.0F},
                              {.x = 2960.0F, .y = 1660.0F}};
static_assert(count(cornerNames) == count(corners) + 1, "one place for each corner");

void appendTwo(TextWriter &out, int32_t number) {
    out.append(number < 10 ? "0" : "", number);
}

void writeGameTime(TextWriter &out) {
    const TimeOfDay now = World::time();
    out.append("T");
    appendTwo(out, now.hour);
    out.append(":");
    appendTwo(out, now.minute);
}

/* As the real ones write it: in UTC, with a Z for that. */
void writeRealTime(TextWriter &out) {
    int32_t now[6] = {}; // NOLINT(misc-const-correctness): the native writes year, month, day, hour, minute and second
    menu::natives::realTime.call(&now[0], &now[1], &now[2], &now[3], &now[4], &now[5]);
    if (now[0] == 0) {
        writeGameTime(out);
        return;
    }
    out.append(now[0], "-");
    appendTwo(out, now[1]);
    out.append("-");
    appendTwo(out, now[2]);
    out.append("  T");
    appendTwo(out, now[3]);
    out.append(":");
    appendTwo(out, now[4]);
    out.append(":");
    appendTwo(out, now[5]);
    out.append("Z");
}

/* Who wears it, or how fast the car is. */
void writeUnit(TextWriter &out) {
    if (isDash) {
        const bool inKmh = speedometer::unit == 1;
        constexpr float mph = 2.237F;
        const float speed = Player::current().vehicle().speed() * (inKmh ? kmh : mph);
        out.append(static_cast<int32_t>(speed), inKmh ? " KM/H" : " MPH");
    }
    out.append(isDash ? "   UNIT " : "BADGE ", badge);
}

/* A round red dot out of flat bars, once in a second. */
void drawDotAt(float x, float y) {
    constexpr uint64_t blink = 1'000'000; /* microseconds */
    constexpr uint32_t red = 0xE02020;
    constexpr int32_t solid = 255;
    constexpr float halves[] = {7.7F, 12.5F, 14.8F, 15.9F, 15.9F, 14.8F, 12.5F, 7.7F}; /* the width of each bar */
    constexpr float barHeight = 4.0F;
    constexpr float radius = 16.0F;
    if (!areKnown(needs<screenBoxNeeds>) || clockMicroseconds() % blink > blink * 6 / 10) {
        return;
    }
    for (int32_t i = 0; i < count(halves); i++) {
        const float top = (static_cast<float>(i) * barHeight) - radius;
        const float half = halves[i];
        fillBox({.left = (x - half) / stageWidth,
                 .top = (y + top) / stageHeight,
                 .right = (x + half) / stageWidth,
                 .bottom = (y + top + barHeight) / stageHeight},
                red, solid);
    }
}

void showLine(const char *text, int32_t size, float x, float y) {
    constexpr uint32_t white = 0xF2F2F2;
    constexpr float width = 860.0F;
    const TextSpan spans[] = {{.text = text, .size = size, .color = white, .font = TextFont::SansBold}};
    showOverlayText({.x = x, .y = y, .width = width, .height = 60.0F}, spans);
}

void drawText() {
    constexpr float lineHeight = 54.0F;
    constexpr float besideDot = 52.0F;
    constexpr float toMiddle = 30.0F; /* of the first line */
    constexpr int32_t big = 40;
    constexpr int32_t small = 34;
    if (corner == 0) {
        return;
    }
    const Corner &at = corners[corner];
    char text[64];
    drawDotAt(at.x + 18.0F, at.y + toMiddle);
    showLine(isDash ? "REC   VEXX DASHCAM" : "REC   VEXX BODYCAM", big, at.x + besideDot, at.y);
    TextWriter time(text);
    if (clock == 0) {
        writeRealTime(time);
    } else {
        writeGameTime(time);
    }
    showLine(text, small, at.x, at.y + lineHeight);
    TextWriter unit(text);
    writeUnit(unit);
    showLine(text, small, at.x, at.y + (2.0F * lineHeight));
}

/* --- Together ------------------------------------------------------------------------------------ */

void writeState(TextWriter &out) {
    constexpr int32_t farthest = 60; /* as in the camera itself */
    const int32_t away = __atomic_load_n(&metresAway, __ATOMIC_ACQUIRE);
    if (!isShowing()) {
        out.append("Off");
    } else if (away > farthest) {
        out.append("Not found, ", away, " m off");
    } else {
        out.append("In its place");
    }
}

void frame() {
    constexpr int32_t firstBadge = 1000;
    constexpr int32_t badges = 9000;
    const Player player = Player::current();
    shown = mayShow(player) ? findMount(player) : CameraMount{};
    if (!isShowing()) {
        steadier.reset();
        return;
    }
    if (badge < firstBadge) {
        badge = firstBadge + randomBelow(badges);
    }
    drawText();
}

void init() {
    isOn = false;
    metresAway = 0;
    shown = {};
    steadier.reset();
}

constexpr IntRange fieldRange = {.min = 60, .max = 120, .step = 5, .initial = 95};
constexpr IntRange lensRange = {.min = 10, .max = 100, .step = 10, .initial = 70};
constexpr IntRange bodyRange = {.min = 0, .max = 100, .step = 10, .initial = 60};
constexpr IntRange shakeRange = {.min = 0, .max = 30, .step = 1, .initial = 4};
constexpr IntRange aheadRange = {.min = 0, .max = 80, .step = 2, .initial = 28};
constexpr IntRange higherRange = {.min = -40, .max = 40, .step = 2, .initial = 0};
constexpr IntRange dashAheadRange = {.min = -200, .max = 300, .step = 5, .initial = 0};
constexpr IntRange dashHigherRange = {.min = -100, .max = 150, .step = 5, .initial = 0};
constexpr IntRange badgeRange = {.min = 0, .max = 9999, .step = 1, .initial = 0};

void resetTuning() {
    fieldOfView = fieldRange.initial;
    ahead = aheadRange.initial;
    higher = higherRange.initial;
    dashAhead = dashAheadRange.initial;
    dashHigher = dashHigherRange.initial;
}

constexpr Setting settings[] = {
    {"bodycam_in_vehicles", inVehicles, vehicleNames, 0},
    {"bodycam_spot", spot, spotNames, 0},
    {"bodycam_field_of_view", fieldOfView, fieldRange},
    {"bodycam_lens", lensChoice, lensNames, 1},
    {"bodycam_lens_strength", lensAmount, lensRange},
    {"bodycam_cheap", isCheap, true},
    {"bodycam_follows_body", bodyAmount, bodyRange},
    {"bodycam_shake", shakeAmount, shakeRange},
    {"bodycam_text", corner, cornerNames, 2},
    {"bodycam_clock", clock, clockNames, 0},
    {"bodycam_badge", badge, badgeRange},
    {"bodycam_ahead", ahead, aheadRange},
    {"bodycam_higher", higher, higherRange},
    {"bodycam_dash_ahead", dashAhead, dashAheadRange},
    {"bodycam_dash_higher", dashHigher, dashHigherRange},
};

constexpr const OffsetId *cameraHookNeeds =
    needs<menu::addresses::gameCamera, menu::addresses::gameCameraClass, menu::values::gameCameraView,
          menu::natives::gameCameraShown, natives::entityBone, menu::natives::entityBonePosition,
          addresses::entityObject, natives::pedVehicle>;

constexpr Item items[] = {
    Toggle("Bodycam", isOn)
        .icon(icons::cctv)
        .needs(cameraHookNeeds)
        .about("You see the game through a police camera on your chest"),
    Choice("In a vehicle", inVehicles, vehicleNames)
        .icon(icons::carSide)
        .withoutPosition()
        .about("The dashcam is for cars and trucks, and also shows your speed"),
    Section("The picture"),
    Choice("Where it sits", spot, spotNames).withoutPosition(),
    Number("Field of view (deg)", fieldOfView, fieldRange).about("Real ones see about 95 to 140 degrees"),
    Choice("Lens", lensChoice, lensNames)
        .withoutPosition()
        .needs(needs<effectNeeds>)
        .about("Not while another screen effect or night vision is on"),
    Number("Lens strength", lensAmount, lensRange, "%"),
    Toggle("Cheap camera look", isCheap).about("Small dots, coloured edges and pale colours"),
    Section("Movement"),
    Number("Follows your body", bodyAmount, bodyRange, "%").about("How much of every step you see; 0 is the calmest"),
    Number("Shake", shakeAmount, shakeRange)
        .needs(needs<menu::natives::cameraShake, menu::natives::cameraShaking, menu::natives::cameraStopShake>)
        .about("As if it hangs loose on your vest"),
    Section("The text"),
    Choice("Text", corner, cornerNames).withoutPosition().about("Date, time and your badge number"),
    Choice("Clock", clock, clockNames).withoutPosition().about("Real ones show the real time in UTC, with a Z"),
    Section("Fine tuning"),
    Number("Forward (cm)", ahead, aheadRange).about("More when you see the inside of your body"),
    Number("Higher (cm)", higher, higherRange),
    Number("Dash forward (cm)", dashAhead, dashAheadRange),
    Number("Dash higher (cm)", dashHigher, dashHigherRange),
    Action("Reset the tuning", resetTuning),
    Info("The camera", writeState),
};

} // namespace

CameraMount mount() {
    return shown;
}

bool isShowing() {
    return shown.object != 0;
}

uint32_t lens() {
    return isShowing() ? lenses[lensChoice] : 0;
}

int32_t lensStrength() {
    return lensAmount;
}

float shake() {
    return isShowing() ? static_cast<float>(shakeAmount) / 10.0F : 0.0F;
}

bool looksCheap() {
    return isShowing() && isCheap;
}

void cameraIsAway(float metres) {
    constexpr float most = 99999.0F;
    __atomic_store_n(&metresAway, static_cast<int32_t>(metres < most ? metres : most), __ATOMIC_RELEASE);
}

} // namespace bodycam

const Feature bodycamFeature = {
    .settings = bodycam::settings,
    .init = bodycam::init,
    .frame = bodycam::frame,
};

const Page bodycamPage = {.title = "Bodycam", .items = bodycam::items};
