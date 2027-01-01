#include "check.hpp"
#include "fake_camera.hpp"
#include "fake_picture.hpp"
#include "fake_street.hpp"
#include "recorded.hpp"

#include "misc/film_look.hpp"
#include "misc/photo.hpp"

#include "ol/ol.hpp"

#include <cmath>
#include <cstring>

/* The bodycam and the dashcam. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Effect = test::Recorded<menu::natives::screenEffect>;
using EffectStrength = test::Recorded<menu::natives::screenEffectStrength>;
using EffectClear = test::Recorded<menu::natives::screenEffectClear>;
using PictureStart = test::Recorded<menu::natives::pictureEffectStart>;
using PictureStop = test::Recorded<menu::natives::pictureEffectStop>;
using Shake = test::Recorded<menu::natives::cameraShake>;
using StopShake = test::Recorded<menu::natives::cameraStopShake>;

constexpr uint32_t securityLens = textKeyOf("Equipment_CCTVLens");
constexpr int32_t player = 0; /* the slot of the player on the street */

/* Along the axes of the person, from their middle. */
Vec3 neck;
Vec3 pelvis;

float strengthOf(const NativeSlot &slot) {
    float strength;
    std::memcpy(&strength, &slot, sizeof strength);
    return strength;
}

bool isAt(const Vec3 &place, const Vec3 &wanted) {
    return place.distance(wanted) < 0.01F;
}

void answerBone(NativeContext *context) {
    const auto name = static_cast<uint32_t>(context->args[2].u);
    const bool isKnown = name == textKeyOf("SKEL_Neck_1") || name == textKeyOf("SKEL_Pelvis");
    context->result[0].i = isKnown ? static_cast<int32_t>(name == textKeyOf("SKEL_Pelvis")) : -1;
}

void answerBonePosition(NativeContext *context) {
    const Vec3 &place = context->args[2].i == 1 ? pelvis : neck;
    std::memcpy(context->result, &place, sizeof(float) * 3);
}

void answerTime(NativeContext *context) {
    constexpr int32_t now[] = {2026, 12, 9, 21, 4, 7};
    for (int32_t i = 0; i < count(now); i++) {
        std::memcpy(context->args[i].p, &now[i], sizeof now[i]);
    }
}

FakeCamera &openBodycam(const char *settings = "") {
    test::start(settings);
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    Street::addPerson();
    neck = {.x = 0.0F, .y = 0.0F, .z = 0.5F};
    pelvis = {.x = 0.0F, .y = 0.0F, .z = 0.0F};
    test::put(
        natives::playerHandle, +[](NativeContext *context) {
            context->result[0].u = Street::Entities::handle(player).lo;
            context->result[1].u = Street::Entities::handle(player).hi;
        });
    test::put(natives::entityBone, answerBone);
    test::put(menu::natives::entityBonePosition, answerBonePosition);
    test::put(menu::natives::realTime, answerTime);
    Effect::use();
    EffectStrength::use();
    EffectClear::use();
    PictureStart::use();
    PictureStop::use();
    Shake::use();
    StopShake::use();
    test::putRest(needs<menu::natives::pictureEffectOn, menu::natives::pictureEffectSide,
                        menu::natives::pictureEffectStrength, menu::natives::cameraShaking, Player::wantedNeeds,
                        menu::natives::policeIgnore, menu::natives::crimesIgnore>);
    FakeCamera &camera = FakeCamera::use();
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Bodycam"));
    return camera;
}

void switchOn() {
    CHECK(test::choose("Bodycam"));
    test::frames(2);
}

/* The camera of the pretend game looks north, and the chest is 28 cm in front of the spine. */
constexpr Vec3 onChest = {.x = 0.0F, .y = 0.28F, .z = 0.35F};

} // namespace

TEST(looksFromTheChest) {
    FakeCamera &camera = openBodycam();
    CHECK(camera.isNormal());
    switchOn();
    CHECK(!camera.isNormal());
    camera.update();
    CHECK(isAt(camera.world(), fake::playerPosition + onChest));
    CHECK_EQUAL(camera.fieldOfView, 95.0F);
    CHECK_EQUAL(camera.forward.y, 1.0F); /* the player still turns it, and aims with it */

    CHECK(test::choose("Bodycam"));
    test::frames(2);
    CHECK(camera.isNormal());
}

/* The game keeps its positions in squares, and whoever forgets that puts the camera somewhere under the map. */
TEST(looksFromTheChestAnywhereOnTheMap) {
    constexpr Vec3 behind = {.y = -4.0F, .z = 1.0F};
    constexpr Vec3 places[] = {
        {.x = -1294.6F, .y = 2700.0F, .z = 11.2F},
        {.x = 5244.7F, .y = -5572.3F, .z = 204.2F},
        {.x = 31.9F, .y = -0.1F, .z = 3.0F},
        {.x = -32.0F, .y = 64.0F, .z = -8.0F},
    };
    FakeCamera &camera = openBodycam();
    switchOn();
    for (const Vec3 &place : places) {
        Street::place(player, place);
        FakeCamera::place = place + behind;
        test::frame();
        camera.update();
        CHECK(isAt(camera.world(), place + onChest));
    }
    CHECK(test::select("The camera"));
    CHECK(test::shows("In its place"));
}

/* Better the normal camera than one under the ground. */
TEST(staysAwayFromACameraThatItCannotFind) {
    FakeCamera &camera = openBodycam();
    switchOn();
    Street::place(player, {.x = 2000.0F, .y = -3000.0F, .z = 10.0F});
    FakeCamera::place = {.x = 2700.0F, .y = -3000.0F, .z = 10.0F};
    test::frame();
    camera.update();
    CHECK(isAt(camera.world(), FakeCamera::place));
    CHECK_EQUAL(camera.fieldOfView, FakeCamera::normalField);
    CHECK(test::select("The camera"));
    test::frame();
    CHECK(test::shows("Not found, 700 m off"));
}

/* The menu runs before the game moves everybody. */
TEST(theCameraIsWhereTheBodyIsNow) {
    constexpr Vec3 step = {.x = 0.3F, .y = 1.0F};
    FakeCamera &camera = openBodycam();
    switchOn();
    Street::place(player, fake::playerPosition + step);
    camera.update();
    CHECK(isAt(camera.world(), fake::playerPosition + step + onChest));
}

TEST(theCameraFallsWithTheBody) {
    FakeCamera &camera = openBodycam("bodycam_follows_body=100");
    switchOn();
    Street::Entities::set(player, 0x40, Vec3{.x = 1.0F}); /* on the back, so up is now south */
    Street::Entities::set(player, 0x50, Vec3{.z = 1.0F});
    test::frame();
    camera.update();
    CHECK(isAt(camera.world(), fake::playerPosition + Vec3{.y = 0.28F - 0.35F}));
}

TEST(aCalmerPictureSeesLessOfEveryStep) {
    constexpr float step = 0.1F;
    float moved[2];
    const char *const settings[] = {"bodycam_follows_body=0", "bodycam_follows_body=100"};
    for (int32_t i = 0; i < 2; i++) {
        FakeCamera &camera = openBodycam(settings[i]);
        switchOn();
        test::frames(10);
        camera.update();
        const float before = camera.position.z;
        neck.z += step;
        pelvis.z += step;
        test::frame();
        camera.update();
        moved[i] = camera.position.z - before;
    }
    CHECK(moved[0] < step * 0.3F);
    CHECK(moved[1] > step * 0.99F);
}

TEST(leavesScopesAndScenesAlone) {
    FakeCamera &camera = openBodycam();
    switchOn();
    FakeCamera::field = 12.0F; /* through a scope */
    camera.update();
    CHECK(isAt(camera.world(), FakeCamera::normalPlace));
    CHECK_EQUAL(camera.fieldOfView, 12.0F);

    FakeCamera::field = FakeCamera::normalField;
    camera.update();
    CHECK_EQUAL(camera.fieldOfView, 95.0F);
    GameCameraShown::result = 0; /* a scene */
    test::frames(2);
    CHECK(camera.isNormal());
    CHECK(!test::shows("VEXX BODYCAM"));
    GameCameraShown::result = 1;
    photoMode = true;
    test::frames(2);
    CHECK(camera.isNormal());
    photoMode = false;
}

/* The game may have taken the person away while the menu did not run. */
TEST(forgetsAnOldPlace) {
    constexpr uint64_t aSecond = 1'000'000;
    FakeCamera &camera = openBodycam();
    switchOn();
    test::game.clock += aSecond;
    camera.update();
    CHECK(isAt(camera.world(), FakeCamera::normalPlace));
    test::frame();
    camera.update();
    CHECK(isAt(camera.world(), fake::playerPosition + onChest));
}

TEST(worksWithoutBones) {
    FakeCamera &camera = openBodycam();
    test::put(natives::entityBone, +[](NativeContext *context) { context->result[0].i = -1; });
    switchOn();
    camera.update();
    CHECK(isAt(camera.world(), fake::playerPosition + onChest));
}

TEST(looksThroughTheWindscreen) {
    constexpr Vec3 parked = {.x = 100.0F, .y = 200.0F, .z = 10.0F};
    FakeCamera &camera = openBodycam("bodycam_in_vehicles=1");
    Street::setModel(static_cast<uint64_t>(VehicleModel::Buffalo19));
    FakeCamera::place = parked + Vec3{.y = -6.0F, .z = 2.0F};
    switchOn();
    CHECK(test::shows("VEXX BODYCAM"));
    const Vehicle car = Street::addCar(parked);
    Street::sit(Street::person(player), car, seats::driver);
    test::frames(2);
    CHECK(test::shows("VEXX DASHCAM"));
    CHECK(test::shows("MPH"));
    camera.update();
    CHECK(isAt(camera.world(), parked + Vec3{.y = 0.95F, .z = 0.62F}));
    CHECK(test::select("Dash higher (cm)"));
    test::press(buttons::padRight);
    test::frame();
    camera.update();
    CHECK(isAt(camera.world(), parked + Vec3{.y = 0.95F, .z = 0.67F}));
}

TEST(theNormalCameraMayComeBackInVehicles) {
    FakeCamera &camera = openBodycam("bodycam_in_vehicles=2");
    switchOn();
    CHECK(!camera.isNormal());
    Street::sit(Street::person(player), Street::addCar(), seats::driver);
    test::frames(2);
    CHECK(camera.isNormal());
    CHECK(!test::shows("REC"));
}

TEST(writesDateTimeAndBadge) {
    openBodycam("bodycam_badge=4127");
    CHECK(!test::shows("REC"));
    switchOn();
    CHECK(test::shows("REC   VEXX BODYCAM"));
    CHECK(test::shows("2026-12-09  T21:04:07Z"));
    CHECK(test::shows("BADGE 4127"));
    CHECK(test::select("Text"));
    test::press(buttons::padLeft);
    test::press(buttons::padLeft);
    test::frame();
    CHECK(!test::shows("VEXX BODYCAM"));
}

TEST(theLensComesAndGoesWithIt) {
    openBodycam();
    CHECK_EQUAL(Effect::count, 0);
    switchOn();
    CHECK_EQUAL(Effect::args[0].u, securityLens);
    CHECK(std::fabs(strengthOf(EffectStrength::args[0]) - 0.7F) < 0.001F);
    CHECK(PictureStart::count > 0);
    CHECK_EQUAL(PictureStop::count, 0);
    const int32_t started = PictureStart::count;
    EffectClear::count = 0;
    CHECK(test::choose("Bodycam"));
    test::frames(2);
    CHECK_EQUAL(EffectClear::count, 1);
    CHECK_EQUAL(PictureStop::count, started);
}

/* What it does to the picture comes on top of a film look, and so does its lens. */
TEST(keepsTheFilmLookUnderIt) {
    constexpr uint32_t filter = textKeyOf("PhotoMode_FilterSpecial05");
    openBodycam("effect_contrast=20\neffect_grain=90\nfilm_look_strength=50");
    FakeEditor::use();
    picture::look.filter = filter;
    test::frames(40); /* until the menu sees that the game shows none of them */
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.1F);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::grain), 0.45F);
    CHECK_EQUAL(Effect::args[0].u, filter);
    switchOn();
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.22F);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::grain), 0.75F);
    CHECK_EQUAL(Effect::args[0].u, securityLens);

    picture::strength = 100;
    test::frames(2);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::grain), 1.0F); /* there is no more */

    CHECK(test::choose("Bodycam"));
    test::frames(2);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.2F);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::grain), 0.9F);
    CHECK_EQUAL(Effect::args[0].u, filter);
}

TEST(shakesOnlyWhileItIsOn) {
    constexpr int32_t enough = 12;
    openBodycam("bodycam_shake=5");
    test::frames(enough);
    CHECK_EQUAL(Shake::count, 0);
    switchOn();
    test::frames(enough);
    CHECK(Shake::count > 0);
    CHECK(std::fabs(strengthOf(Shake::args[1]) - 0.5F) < 0.001F);
    StopShake::count = 0;
    CHECK(test::choose("Bodycam"));
    test::frames(2);
    CHECK_EQUAL(StopShake::count, 1);
    Shake::count = 0;
    test::frames(enough);
    CHECK_EQUAL(Shake::count, 0);
}
