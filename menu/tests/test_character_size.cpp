#include "check.hpp"
#include "fake_camera.hpp"
#include "fake_street.hpp"

#include "common/pose.hpp"

#include <cmath>
#include <cstring>

/* Giant and tiny people. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Entities = Street::Entities;

constexpr float ownHeight = 0.05F; /* of the first bone, from the middle of the person */
constexpr float footHeight = -0.95F;
constexpr float sole = 0.03F;
constexpr float ground = footHeight - sole;
constexpr float headHeight = 0.65F;

/* Somebody with a few bones, as the game keeps them. */
struct FakeBody {
    enum Number : int32_t { Root, Pelvis, LeftFoot, Helper, RightFoot, Head, Sleeve, count };
    static constexpr int32_t posed = count - 1; /* the helper has no place */
    static constexpr int32_t inFirstPart = Sleeve;

    struct NormalBone {
        Vec3 turn = {.w = 1.0F};
        float place[3] = {};
        uint32_t name = 0;
        float size[3] = {1.0F, 1.0F, 1.0F};
        uint32_t unknown[6] = {};
        uint16_t unknown2 = 0;
        int16_t parent = 0;
        uint32_t unknown3[2] = {};
    };
    static_assert(sizeof(NormalBone) == 0x50);

    /* A part of the person, with the normal pose of its bones. */
    struct Part {
        alignas(16) uint8_t fields[0x80];
        NormalBone bones[count];
        Vec3 inverses[count][4];

        void start(int32_t bonesHere) {
            const void *const first = bones;
            const void *const back = inverses;
            const auto size = static_cast<uint16_t>(bonesHere);
            std::memset(fields, 0, sizeof fields);
            std::memcpy(fields + 0x28, &first, sizeof first);
            std::memcpy(fields + 0x30, &back, sizeof back);
            std::memcpy(fields + 0x6c, &size, sizeof size);
        }
    };

    struct Places {
        PosedBone fromParent[posed];
        PosedBone between;
        PosedBone inPerson[posed];
        int16_t list[count];
    };

    alignas(16) uint8_t state[0x400];
    alignas(16) uint8_t holder[0x400];
    Part *body;
    Part sleeve;
    Places places;
    bool usesNormalSize = true;
    bool usesNormalHeight = true;
    float animatedHeight = ownHeight; /* of the first bone, when the animation has one */

    static void startModel(Part &part) {
        part.start(inFirstPart);
        const auto put = [&part](Number number, const char *name, float height, int16_t parent) {
            part.bones[number] = {.place = {0.0F, 0.0F, height}, .name = nameOf(name), .parent = parent};
        };
        put(Root, "SKEL_ROOT", ownHeight, -1);
        put(Pelvis, "SKEL_Pelvis", 0.0F, Root);
        put(LeftFoot, "SKEL_L_Foot", footHeight - ownHeight, Pelvis);
        put(Helper, "IK_Helper", -1.5F, Root);
        put(RightFoot, "SKEL_R_Foot", footHeight - ownHeight, Pelvis);
        put(Head, "SKEL_Head", headHeight - ownHeight, Pelvis);
        part.inverses[Root][0] = {.x = 1.0F};
        part.inverses[Root][1] = {.y = 1.0F};
        part.inverses[Root][2] = {.z = 1.0F};
        part.inverses[Root][3] = {.z = -ownHeight};
    }

    static uint32_t nameOf(const char *text) {
        uint32_t key = 0;
        for (; *text != '\0'; text++) {
            const char letter = *text >= 'A' && *text <= 'Z' ? static_cast<char>(*text + ('a' - 'A')) : *text;
            key += static_cast<uint8_t>(letter);
            key += key << 10U;
            key ^= key >> 6U;
        }
        key += key << 3U;
        key ^= key >> 11U;
        return key + (key << 15U);
    }

    void start(Part &model) {
        body = &model;
        usesNormalSize = true;
        usesNormalHeight = true;
        animatedHeight = ownHeight;
        std::memset(state, 0, sizeof state);
        std::memset(holder, 0, sizeof holder);
        sleeve.start(count - inFirstPart);
        sleeve.bones[0] = {.place = {0.2F, 0.0F, 0.3F}, .name = 1, .parent = -1};
        const void *const first = &places;
        const uint32_t parts = 2;
        const void *const all[] = {body, &sleeve};
        const uint32_t withPlace = posed;
        std::memcpy(state, &first, sizeof first);
        std::memcpy(state + 0x14, &parts, sizeof parts);
        std::memcpy(state + 0x18, all, sizeof all);
        std::memcpy(state + 0x1d8, &withPlace, sizeof withPlace);
        int16_t next = 0;
        for (int32_t i = 0; i < count; i++) {
            places.list[i] = i == Helper ? int16_t{-1} : next++;
        }
        work();
    }

    /* The game does this for each picture. */
    void work() {
        for (int32_t i = 0; i < count; i++) {
            const int32_t index = places.list[i];
            if (index < 0) {
                continue;
            }
            const NormalBone &bone = i < inFirstPart ? body->bones[i] : sleeve.bones[i - inFirstPart];
            PosedBone &own = places.fromParent[index];
            own = {.turn = bone.turn,
                   .place = {.x = bone.place[0], .y = bone.place[1], .z = bone.place[2]},
                   .size = {.x = bone.size[0], .y = bone.size[1], .z = bone.size[2]}};
            if (i == Root) {
                own.size = usesNormalSize ? own.size : Vec3{.x = 1.0F, .y = 1.0F, .z = 1.0F};
                own.place.z = usesNormalHeight ? own.place.z : animatedHeight;
                places.inPerson[index] = own;
                continue;
            }
            const PosedBone &parent = places.inPerson[places.list[i < inFirstPart ? bone.parent : int16_t{Pelvis}]];
            places.inPerson[index] = {.turn = own.turn,
                                      .place = parent.place + (own.place * parent.size.x),
                                      .size = own.size * parent.size.x};
        }
    }

    [[nodiscard]] const PosedBone &at(Number number) const { return places.inPerson[places.list[number]]; }
};

FakeBody::Part jason;
FakeBody::Part stranger;
FakeBody bodies[3];
FakeCamera *camera;

void hangOn(int32_t slot, FakeBody &body, size_t first = 0xf0, size_t second = 0x10) {
    const void *const state = body.state;
    const void *const holder = body.holder;
    std::memcpy(body.holder + second, &state, sizeof state);
    Entities::set(slot, first, holder);
}

/* With the bones worked out again for each picture, before the camera. */
void pictures(int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        for (FakeBody &body : bodies) {
            if (body.body != nullptr) {
                body.work();
            }
        }
        test::frame();
        camera->update();
    }
}

bool isNear(float value, float wanted) {
    return std::fabs(value - wanted) < 0.002F;
}

/* Feet on the ground, and everything else further away from it or closer. */
bool hasSize(const FakeBody &body, float size) {
    return isNear(body.at(FakeBody::Head).size.x, size) && isNear(body.at(FakeBody::Sleeve).size.z, size) &&
           isNear(body.at(FakeBody::LeftFoot).place.z, ground + (sole * size)) &&
           isNear(body.at(FakeBody::Head).place.z, ground + ((headHeight - ground) * size));
}

bool isDrawnWith(int32_t slot, float more) {
    float across;
    std::memcpy(&across, reinterpret_cast<const void *>(Entities::object(slot) + 0x5c), sizeof across);
    return isNear(across, more);
}

void answerBone(NativeContext *context) {
    const auto name = static_cast<uint32_t>(context->args[2].u);
    context->result[0].i = -1;
    for (int32_t i = 0; i < FakeBody::inFirstPart; i++) {
        context->result[0].i = jason.bones[i].name == name ? i : context->result[0].i;
    }
}

void answerBonePosition(NativeContext *context) {
    const uint64_t slot = context->args[0].u - Entities::firstHandle;
    const Vec3 place = bodies[slot].at(static_cast<FakeBody::Number>(context->args[2].i)).place;
    std::memcpy(context->result, &place, sizeof place);
}

/* The player, somebody with another model, and somebody with the player's model. */
void openPage(bool hasBones = true) {
    test::start();
    Street::use();
    Entities::listAs(EntityKind::Person);
    camera = &FakeCamera::use();
    FakeBody::startModel(jason);
    FakeBody::startModel(stranger);
    for (int32_t i = 0; i < count(bodies); i++) {
        Street::addPerson(fake::playerPosition + Vec3{.x = 5.0F * static_cast<float>(i)});
        bodies[i].start(i == 1 ? stranger : jason);
        if (hasBones) {
            hangOn(i, bodies[i]);
        }
    }
    test::put(
        natives::playerHandle, +[](NativeContext *context) {
            context->result[0].u = Street::person(0).handle().lo;
            context->result[1].u = Street::person(0).handle().hi;
        });
    test::put(natives::entityBone, answerBone);
    test::put(menu::natives::entityBonePosition, answerBonePosition);
    test::put(natives::entityVelocity, +[](NativeContext *context) { std::memset(context->result, 0, sizeof(Vec3)); });
    test::openMenu();
    CHECK(test::choose("Self Menu"));
    CHECK(test::choose("Character size"));
    CHECK(test::select("My size (%)"));
}

void press(uint32_t button, int32_t times) {
    for (int32_t i = 0; i < times; i++) {
        test::press(button);
    }
}

void goBackToNormal() {
    CHECK(test::choose("Normal size"));
    pictures(100);
}

} // namespace

TEST(startsWithNormalPeople) {
    openPage();
    pictures(5);
    CHECK(camera->isNormal());
    CHECK(hasSize(bodies[0], 1.0F));
    CHECK(isNear(jason.bones[0].place[2], ownHeight));
}

TEST(makesThePlayerAGiantWhoStandsOnTheGround) {
    openPage();
    press(buttons::padRight, 20);
    pictures(5);
    CHECK(hasSize(bodies[0], 3.0F));
    CHECK(hasSize(bodies[1], 1.0F));
    pictures(100);
    CHECK(hasSize(bodies[0], 3.0F));
    CHECK(test::logged("my size: 300%, way 1, at 0xf0 0x10, ready"));

    goBackToNormal();
    CHECK(hasSize(bodies[0], 1.0F));
    CHECK_EQUAL(jason.bones[0].size[1], 1.0F);
    CHECK_EQUAL(jason.bones[0].place[2], ownHeight);
}

TEST(makesThePlayerTiny) {
    openPage();
    press(buttons::padLeft, 20);
    pictures(5);
    CHECK(hasSize(bodies[0], 0.1F)); /* the smallest is a tenth */
    goBackToNormal();
    CHECK(hasSize(bodies[0], 1.0F));
}

TEST(resizesEverybodyElse) {
    openPage();
    CHECK(test::select("Everybody else (%)"));
    press(buttons::padRight, 10);
    pictures(20);
    CHECK(hasSize(bodies[0], 1.0F));
    CHECK(hasSize(bodies[1], 2.0F));
    CHECK(hasSize(bodies[2], 2.0F)); /* the same model as the player, who stays normal */

    CHECK(test::select("My size (%)"));
    press(buttons::padLeft, 5);
    pictures(20);
    CHECK(hasSize(bodies[0], 0.5F));
    CHECK(hasSize(bodies[1], 2.0F));
    CHECK(hasSize(bodies[2], 2.0F));
    pictures(400);
    CHECK(test::logged("other sizes: 200%, 1 ready, 1 fixed, 0 not, 2 bodies"));
    goBackToNormal();
    CHECK(hasSize(bodies[1], 1.0F));
}

/* More people and more models than the first version could count. */
TEST(resizesAWholeCrowd) {
    constexpr int32_t many = Street::size - count(bodies);
    static FakeBody::Part models[many];
    static FakeBody crowd[many];
    openPage();
    for (int32_t i = 0; i < many; i++) {
        FakeBody::startModel(models[i]);
        crowd[i].start(i % 4 == 0 ? jason : models[i]);
        crowd[i].usesNormalSize = i % 3 != 0;
        const Person person = Street::addPerson(fake::playerPosition + Vec3{.x = 10.0F, .y = 0.3F * i});
        CHECK(person);
        hangOn(count(bodies) + i, crowd[i]);
    }
    CHECK(test::select("Everybody else (%)"));
    press(buttons::padRight, 5);
    for (int32_t i = 0; i < 40; i++) {
        for (FakeBody &body : crowd) {
            body.work();
        }
        pictures(1);
    }
    CHECK(hasSize(bodies[0], 1.0F));
    int32_t changed = 0;
    for (const FakeBody &body : crowd) {
        changed += hasSize(body, 1.5F) ? 1 : 0;
    }
    CHECK_EQUAL(changed, many);
    goBackToNormal();
}

TEST(mixesGiantsAndTinyPeople) {
    openPage();
    CHECK(test::choose("A mix of giants and tiny people"));
    pictures(20);
    const float size = bodies[1].at(FakeBody::Head).size.x;
    CHECK(!isNear(size, 1.0F));
    pictures(20);
    CHECK_EQUAL(bodies[1].at(FakeBody::Head).size.x, size);
    CHECK(hasSize(bodies[0], 1.0F));
    goBackToNormal();
    CHECK(hasSize(bodies[1], 1.0F));
}

/* Another version of the game may keep the bones elsewhere, and what looks like a pointer may lead nowhere. */
TEST(findsTheBonesInAnotherPlace) {
    openPage(false);
    const uintptr_t nowhere = 0x7000'1234'5670;
    Entities::set(0, 0xf0, nowhere);
    Entities::set(0, 0x100, nowhere);
    std::memcpy(bodies[0].holder + 0x8, &nowhere, sizeof nowhere);
    hangOn(0, bodies[0], 0x148, 0x60);
    press(buttons::padRight, 10);
    pictures(100);
    CHECK(hasSize(bodies[0], 2.0F));
    CHECK(test::logged("at 0x148 0x60"));
    goBackToNormal();
}

/* The pose of somebody else is not the player's. */
TEST(takesOnlyThePoseOfThePlayer) {
    openPage(false);
    bodies[1].places.inPerson[bodies[1].places.list[FakeBody::Head]].place.x = 3.0F;
    hangOn(0, bodies[1], 0x110, 0x20);
    hangOn(0, bodies[0], 0x148, 0x60);
    press(buttons::padRight, 10);
    for (int32_t i = 0; i < 100; i++) {
        bodies[0].work();
        test::frame();
    }
    CHECK(hasSize(bodies[0], 2.0F));
    CHECK_EQUAL(stranger.bones[0].size[0], 1.0F);
    CHECK(test::choose("Normal size"));
    test::frames(40);
}

/* When the game does not care about the normal pose, each person's own bones do it. */
TEST(resizesTheBonesThemselvesWhenTheNormalPoseIsNotUsed) {
    openPage();
    for (FakeBody &body : bodies) {
        body.usesNormalSize = false;
        body.usesNormalHeight = false;
    }
    press(buttons::padRight, 20);
    pictures(200);
    CHECK(hasSize(bodies[0], 3.0F));
    CHECK(!camera->isNormal());
    /* The game does not work out everybody for each picture, and nobody may grow twice. */
    for (int32_t i = 0; i < 20; i++) {
        test::frame();
        camera->update();
    }
    CHECK(hasSize(bodies[0], 3.0F));
    goBackToNormal();
    CHECK(hasSize(bodies[0], 1.0F));
    CHECK(camera->isNormal());
}

/* An animation can have a size or a height of its own, and only for some people. */
TEST(resizesThoseWhoseAnimationHasItsOwnSize) {
    openPage();
    bodies[0].usesNormalHeight = false;
    bodies[1].usesNormalSize = false;
    bodies[2].usesNormalSize = false;
    bodies[2].usesNormalHeight = false;
    press(buttons::padRight, 10);
    CHECK(test::select("Everybody else (%)"));
    press(buttons::padLeft, 7);
    pictures(20);
    CHECK(hasSize(bodies[0], 2.0F));
    CHECK(hasSize(bodies[1], 0.3F));
    CHECK(hasSize(bodies[2], 0.3F));
    /* And the next animation has none. */
    bodies[1].usesNormalSize = true;
    pictures(1);
    CHECK(hasSize(bodies[1], 0.3F));
    goBackToNormal();
    CHECK(hasSize(bodies[0], 1.0F));
    CHECK(hasSize(bodies[1], 1.0F));
    CHECK(hasSize(bodies[2], 1.0F));
}

/* The middle of somebody who lies there is on the ground, and a giant must not float above it. */
TEST(somebodyWhoLiesDownStaysOnTheGround) {
    openPage();
    const auto lieDown = [](FakeBody::Part &model) {
        for (const auto number : {FakeBody::LeftFoot, FakeBody::RightFoot, FakeBody::Head}) {
            model.bones[number].place[2] = -0.1F;
        }
    };
    press(buttons::padRight, 20);
    pictures(20);
    CHECK(hasSize(bodies[0], 3.0F));
    lieDown(jason);
    pictures(3);
    const PosedBone &head = bodies[0].at(FakeBody::Head);
    const PosedBone &root = bodies[0].at(FakeBody::Root);
    const float lowest = ownHeight - 0.1F - sole;
    CHECK(isNear(head.size.x, 3.0F));
    CHECK(isNear(head.place.z, lowest + (sole * 3.0F)));
    CHECK(isNear(root.place.z, lowest + ((ownHeight - lowest) * 3.0F)));
    goBackToNormal();
}

TEST(noGiantSitsInACar) {
    openPage();
    const Vehicle car = Street::addCar();
    press(buttons::padRight, 20);
    pictures(20);
    CHECK(hasSize(bodies[0], 3.0F));
    Street::sit(Street::person(0), car, seats::driver);
    pictures(20);
    CHECK(hasSize(bodies[0], 1.0F));
    Street::getOut(Street::person(0));
    pictures(20);
    CHECK(hasSize(bodies[0], 3.0F));

    /* Somebody tiny does, and on the seat instead of down at the pedals. */
    press(buttons::padLeft, 25);
    Street::sit(Street::person(0), car, seats::driver);
    pictures(20);
    const PosedBone &root = bodies[0].at(FakeBody::Root);
    CHECK(isNear(root.size.x, 0.5F));
    CHECK(isNear(root.place.z, ownHeight - 0.075F));
    goBackToNormal();
}

/* The game takes a model out of memory and loads it again, which makes it normal. */
TEST(resizesAModelAgainThatTheGameHasLoadedAgain) {
    openPage();
    press(buttons::padRight, 10);
    pictures(10);
    FakeBody::startModel(jason);
    pictures(10);
    CHECK_EQUAL(jason.bones[0].size[0], 2.0F);
    CHECK(hasSize(bodies[0], 2.0F));
    goBackToNormal();
}

/* The bones of somebody can move to another place in memory at any time. */
TEST(followsBonesThatMove) {
    static FakeBody::Places places;
    openPage();
    CHECK(test::select("Everybody else (%)"));
    press(buttons::padRight, 10);
    pictures(20);
    places = bodies[2].places;
    const void *const there = &places;
    std::memcpy(bodies[2].state, &there, sizeof there);
    places.inPerson[0] = {.turn = {.w = 1.0F}, .place = {.z = ownHeight}, .size = {.x = 1.0F, .y = 1.0F, .z = 1.0F}};
    pictures(10);
    CHECK(isNear(places.inPerson[0].size.x, 2.0F));
    goBackToNormal();
}

TEST(resizesTheWholePersonWithoutBones) {
    openPage(false);
    press(buttons::padRight, 10);
    pictures(250);
    CHECK(isDrawnWith(0, 1.0F));
    CHECK(isDrawnWith(1, 0.0F));
    goBackToNormal();
    CHECK(isDrawnWith(0, 0.0F));
}

/* On a console that keeps the normal poses from being changed. */
TEST(leavesMemoryAloneThatMayNotBeChanged) {
    openPage();
    test::game.host.memoryRights = nullptr;
    press(buttons::padRight, 10);
    pictures(250);
    CHECK_EQUAL(jason.bones[0].size[0], 1.0F);
    CHECK(isDrawnWith(0, 1.0F));
    goBackToNormal();
}

/* As after the menu was started again in the middle of it. */
TEST(knowsPeopleOfAnotherSizeFromAnEarlierStart) {
    openPage();
    for (float &size : jason.bones[0].size) {
        size = 4.0F;
    }
    jason.bones[0].place[2] = 3.2F;
    press(buttons::padRight, 10);
    pictures(10);
    CHECK(hasSize(bodies[0], 2.0F));
    goBackToNormal();
    CHECK(hasSize(bodies[0], 1.0F));
    CHECK(isNear(jason.bones[0].place[2], ownHeight));
}

/* The game can take the model out of memory and put something else there. */
TEST(leavesWhatIsThereNowAlone) {
    openPage();
    press(buttons::padRight, 10);
    pictures(10);
    for (const int32_t slot : {0, 2}) {
        bodies[slot].start(stranger);
        hangOn(slot, bodies[slot]);
    }
    std::memset(static_cast<void *>(&jason), 0x33, sizeof jason);
    pictures(60);
    CHECK_EQUAL(jason.fields[0x28], 0x33);
    CHECK(hasSize(bodies[0], 2.0F));
    goBackToNormal();
}

TEST(changesWaysOnlyWithNormalPeople) {
    openPage();
    press(buttons::padRight, 10);
    pictures(20);
    CHECK(test::select("How it is done"));
    press(buttons::padRight, 2);
    pictures(80);
    CHECK_EQUAL(jason.bones[0].size[0], 1.0F);
    CHECK(hasSize(bodies[0], 2.0F));
    press(buttons::padRight, 1);
    pictures(120);
    CHECK(isDrawnWith(0, 1.0F));
    CHECK(hasSize(bodies[0], 1.0F));
    press(buttons::padLeft, 3);
    pictures(120);
    CHECK(isDrawnWith(0, 0.0F));
    CHECK(hasSize(bodies[0], 2.0F));
    goBackToNormal();
}

/* The game has the camera a bit behind and above the player, who looks north. */
void putCamera(float behind, float above) {
    FakeCamera::place = fake::playerPosition + Vec3{.y = -behind, .z = above};
}

Vec3 cameraFromPlayer() {
    return camera->world() - fake::playerPosition;
}

constexpr float shoulders = 0.6F;

TEST(theCameraMovesWithTheSize) {
    openPage();
    putCamera(3.0F, 0.9F);
    press(buttons::padRight, 10);
    pictures(150);
    const float point = ground + ((shoulders - ground) * 2.0F);
    CHECK(isNear(cameraFromPlayer().y, -6.0F));
    CHECK(isNear(cameraFromPlayer().z, point + 0.6F));
    CHECK(test::choose("Camera that fits my size"));
    pictures(150);
    CHECK(isNear(cameraFromPlayer().y, -3.0F));
    CHECK(isNear(cameraFromPlayer().z, 0.9F));
    CHECK(test::choose("Camera that fits my size"));
    goBackToNormal();
    CHECK(camera->isNormal());
}

/* Below half of the size the camera was in the player, or below the ground when they looked up. */
TEST(theCameraStaysOutOfSomebodyTiny) {
    openPage();
    press(buttons::padLeft, 9);
    for (const float above : {-0.8F, 0.0F, 0.6F, 1.5F}) {
        for (const float behind : {0.8F, 1.3F, 3.0F}) {
            putCamera(behind, above);
            pictures(150);
            const Vec3 point = {.z = ground + ((shoulders - ground) * 0.1F)};
            const float before = Vec3{.y = -behind, .z = above - shoulders}.length();
            const float now = cameraFromPlayer().distance(point);
            CHECK(now >= (before < 1.35F ? before : 1.35F) - 0.01F);
            CHECK(now <= 1.36F);
        }
    }
    goBackToNormal();
}

/* A wall behind the player, or the ground below the camera. */
TEST(theCameraStaysInFrontOfAWall) {
    static float free;
    static Vec3 from;
    static Vec3 way;
    openPage();
    test::put(
        natives::rayStart, +[](NativeContext *context) {
            Vec3 to;
            std::memcpy(&from, context->args, sizeof from);
            std::memcpy(&to, &context->args[2], sizeof to);
            way = to - from;
            context->result[0].u = 1;
        });
    test::put(
        natives::rayResult, +[](NativeContext *context) {
            const int32_t hit = way.length() >= free ? 1 : 0;
            const Vec3 end = from + (way.normalized() * free);
            std::memcpy(context->args[1].p, &hit, sizeof hit);
            std::memcpy(context->args[2].p, &end, sizeof end);
            context->result[0].u = 2;
        });
    putCamera(3.0F, shoulders);
    press(buttons::padRight, 10);
    free = 1000.0F;
    pictures(150);
    CHECK(isNear(cameraFromPlayer().y, -6.0F));
    free = 2.0F;
    pictures(3);
    CHECK(isNear(cameraFromPlayer().y, -(2.0F - 0.15F)));
    free = 1000.0F;
    pictures(1);
    CHECK(cameraFromPlayer().y > -3.0F); /* slowly back */
    pictures(150);
    CHECK(isNear(cameraFromPlayer().y, -6.0F));
    goBackToNormal();
}

TEST(theEyesOfSomebodyTinyAreLow) {
    openPage();
    test::put(menu::natives::firstPersonOn, +[](NativeContext *context) { context->result[0].u = 1; });
    putCamera(0.0F, headHeight);
    press(buttons::padLeft, 5);
    pictures(150);
    CHECK(isNear(cameraFromPlayer().z, ground + ((headHeight - ground) * 0.5F)));
    /* The game may do it by itself, when its camera is in the head. */
    putCamera(0.0F, ground + ((headHeight - ground) * 0.5F));
    pictures(5);
    CHECK(isNear(cameraFromPlayer().z, ground + ((headHeight - ground) * 0.5F)));
    goBackToNormal();
}

TEST(aGiantsStepsKnockPeopleOver) {
    using Blast = test::Recorded<natives::explosion>;
    openPage();
    Blast::use();
    test::putRest(needs<menu::natives::pedIsDown, menu::natives::entityWake, menu::natives::pedSwimming>);
    test::put(
        natives::entityVelocity, +[](NativeContext *context) {
            const Vec3 walking = {.y = context->args[0].u == Street::person(0).handle().lo ? 1.5F : 0.0F};
            std::memcpy(context->result, &walking, sizeof walking);
        });
    Entities::set(1, 0xe8, uint32_t{(1U << 18U) | 0x4U}); /* of the street */
    const auto walk = [] {
        for (int32_t i = 0; i < 40; i++) {
            const float up = (i / 10) % 2 == 0 ? 0.2F : 0.0F;
            jason.bones[FakeBody::LeftFoot].place[2] = footHeight - ownHeight + up;
            jason.bones[FakeBody::RightFoot].place[2] = footHeight - ownHeight + 0.2F - up;
            pictures(1);
        }
    };
    walk();
    CHECK_EQUAL(Blast::count, 0);
    press(buttons::padRight, 40);
    CHECK(test::choose("Speed that fits my size"));
    Street::place(1, fake::playerPosition + Vec3{.x = 2.0F});
    walk();
    CHECK(Blast::count > 0);
    CHECK(test::choose("Heavy steps"));
    pictures(60);
    const int32_t before = Blast::count;
    walk();
    CHECK_EQUAL(Blast::count, before);
    CHECK(test::choose("Heavy steps"));
    CHECK(test::choose("Speed that fits my size"));
    goBackToNormal();
}
