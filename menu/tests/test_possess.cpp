#include "check.hpp"
#include "fake_street.hpp"

#include "common/people.hpp"
#include "common/topple.hpp"
#include "recorded.hpp"
#include "self/self.hpp"
#include "self/story_partner.hpp"

#include <cstring>
#include <map>
#include <string>

/* Possess and clone in the Self Menu. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Become = test::Recorded<menu::natives::playerBecome>;
using Attack = Street::Attack;
using Stop = Street::StopTasks;
using Walk = test::Recorded<natives::pedWalkTo>;
using Harm = test::Recorded<natives::entitySetHealth>;
using Move = test::Recorded<natives::entityMove>;
using Wear = test::Recorded<natives::pedWear>;

constexpr size_t archetypeField = 0x20;
constexpr uint32_t human = 0xf6a70676;
constexpr uint32_t deer = 1;

/* The start of a model's data, where FakeStreet has the species. */
struct Archetype {
    uint32_t species;
    uint32_t unknown[23];
    uint64_t model;
    uint32_t unknown2[6];
};

Archetype archetypes[4]; /* of the player, and of those on the street */

void setSpecies(int32_t slot, uint32_t kind) {
    archetypes[slot + 1].species = kind;
    Street::Entities::set(slot, archetypeField, static_cast<const Archetype *>(&archetypes[slot + 1]));
}

void setPlayerSpecies(uint32_t kind) {
    const Archetype *const own = archetypes;
    archetypes[0].species = kind;
    std::memcpy(fake::playerObject + archetypeField, &own, sizeof own);
}

Handle body;                       /* whom the player is */
std::map<uint64_t, bool> isHidden; /* by the first half of the handle */

void beInOwnBody() {
    body = fake::player;
    isHidden.clear();
    test::put(
        menu::natives::playerBecome, +[](NativeContext *context) {
            Become::count++;
            Become::args[1] = context->args[1];
            body = {.lo = context->args[1].u, .hi = context->args[2].u};
            context->result[0].u = 1;
        });
    test::put(
        natives::playerHandle, +[](NativeContext *context) {
            context->result[0].u = body.lo;
            context->result[1].u = body.hi;
        });
    test::put(
        natives::entityVisible,
        +[](NativeContext *context) { isHidden[context->args[0].u] = (context->args[2].u & 1U) == 0; });
}

template <typename Fill> void openPage(Fill fill) {
    test::start();
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    Become::use();
    beInOwnBody();
    Walk::use();
    Move::use();
    Harm::use();
    test::putRest(needs<nearbyNeeds, natives::entityKeep, Person::healthNeeds, Topple::needs, natives::pedWalkTo,
                        StoryPartner::needs>);
    fill();
    test::openMenu();
    CHECK(test::choose("Self Menu"));
    CHECK(test::choose("Possess and clone"));
}

void pull(int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame(buttons::r2);
    }
}

void letGo() {
    test::frames(2);
}

} // namespace

TEST(becomesTheNearestAnimal) {
    openPage([] {
        Street::addPerson(fake::playerPosition + Vec3{.x = 3.0F});
        Street::addPerson(fake::playerPosition + Vec3{.x = 30.0F});
        setSpecies(0, human);
        setSpecies(1, deer);
    });
    CHECK(test::choose("Become the nearest animal"));
    CHECK_EQUAL(Become::count, 1);
    CHECK_EQUAL(Become::args[1].u, Street::person(1).handle().lo);
    CHECK(test::choose("Return to my character"));
    CHECK_EQUAL(Become::count, 2);

    setSpecies(1, human);
    CHECK(test::choose("Become the nearest animal"));
    CHECK_EQUAL(Become::count, 2);
}

TEST(playsAsAnAnimalFromTheModelChanger) {
    openPage([] {
        test::putRest(needs<outfitNeeds, personNeeds, Entity::removeNeeds>);
        test::putRest(playAsWholeNeeds);
    });
    test::press(buttons::circle);
    CHECK(test::choose("Player Model Menu"));
    CHECK(test::choose("Model Changer"));
    const CatalogGroup &dogs = peopleGroups[peopleGroup::firstAnimals];
    CHECK(test::choose((std::string(dogs.name) + " (" + std::to_string(dogs.entries.size()) + ")").c_str()));
    test::press(buttons::cross);
    test::frames(10);
    CHECK_EQUAL(Street::next, 1);
    CHECK_EQUAL(Become::count, 1);
    CHECK_EQUAL(Become::args[1].u, Street::person(0).handle().lo);

    test::press(buttons::cross); /* another one, and the first goes away */
    test::frames(10);
    CHECK_EQUAL(Become::count, 2);
    test::frames(40);
    CHECK(Street::isGone(Street::person(0)));
    CHECK(!Street::isGone(Street::person(1)));
    setSpecies(1, deer);
    test::frames(3);
    CHECK(!isHidden[fake::player.lo]); /* it waits there, for everybody to see */

    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Random model"));
    CHECK(test::game.help.find("You are an animal") != std::string::npos);
    CHECK(test::choose("Back to my character"));
    CHECK_EQUAL(Become::count, 3);
    CHECK_EQUAL(Become::args[1].u, fake::player.lo);
    CHECK_EQUAL(Move::count, 0);
    test::frames(40);
    CHECK(Street::isGone(Street::person(1)));
}

namespace {

constexpr uint64_t lucia = 0x6b13b6b43f959856;
constexpr uint64_t jason = 0xfbf1dae41545b75d;
constexpr uint64_t medicWoman = hashOf("s_f_x_aa_hotelstaffcasual_00");

void bePlayer(uint64_t model) {
    setPlayerSpecies(human);
    archetypes[0].model = model;
}

void makeHuman(int32_t slot, uint64_t model) {
    setSpecies(slot, human);
    archetypes[slot + 1].model = model;
}

void openModelsAs(uint64_t model) {
    openPage([] {
        test::putRest(needs<outfitNeeds, personNeeds, Entity::removeNeeds, Person::reviveNeeds>);
        test::putRest(playAsWholeNeeds);
    });
    Wear::use();
    bePlayer(model);
    test::press(buttons::circle);
    CHECK(test::choose("Player Model Menu"));
    test::frames(130);
}

std::string titleOf(int32_t group) {
    return std::string(peopleGroups[group].name) + " (" + std::to_string(peopleGroups[group].entries.size()) + ")";
}

/* The first one of a group. */
void chooseFrom(int32_t group) {
    CHECK(test::choose("Model Changer"));
    CHECK(test::choose(titleOf(group).c_str()));
    test::press(buttons::cross);
    test::frames(10);
    test::press(buttons::circle);
    test::press(buttons::circle);
}

void chooseMainCharacter(const char *name) {
    CHECK(test::choose("Model Changer"));
    CHECK(test::choose(titleOf(0).c_str()));
    CHECK(test::choose(name));
    test::frames(10);
    test::press(buttons::circle);
    test::press(buttons::circle);
}

/* The choice is kept between the tests, as it is a setting. */
void setBody(const char *wanted) {
    for (int32_t i = 0; i < 3 && !test::shows(wanted); i++) {
        CHECK(test::choose("Body of a new model"));
    }
    CHECK(test::shows(wanted));
}

} // namespace

TEST(knowsTheSexOfAModel) {
    CHECK(sexOf(lucia) == Sex::Female);
    CHECK(sexOf(jason) == Sex::Male);
    CHECK(sexOf(medicWoman) == Sex::Female);
    CHECK(sexOf(hashOf("fro_gasme_f_01")) == Sex::Female);
    CHECK(sexOf(hashOf("cs_abel")) == Sex::Unknown);
    CHECK(sexOf(1) == Sex::Unknown);
    /* Only the list of the story does not say it. */
    constexpr int32_t firstWithSex = 2;
    for (int32_t group = firstWithSex; group < peopleGroup::firstAnimals; group++) {
        for (const CatalogEntry &entry : peopleGroups[group].entries) {
            CHECK(sexOf(entry.id) != Sex::Unknown);
        }
    }
}

TEST(getsAWholeBodyOfTheOtherSex) {
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    CHECK_EQUAL(Become::count, 1);
    CHECK_EQUAL(Become::args[1].u, Street::person(0).handle().lo);
    CHECK_EQUAL(Wear::count, 0);
    makeHuman(0, lucia);
    test::frames(3);
    CHECK(isHidden[fake::player.lo]);
    CHECK_EQUAL(Move::count, 0);

    /* Their own body went home, and comes to where the player is now. */
    const Vec3 far = fake::playerPosition + Vec3{.x = 500.0F};
    Street::place(0, far);
    CHECK(test::choose("Back to my character"));
    CHECK_EQUAL(Move::count, 1);
    CHECK_EQUAL(Move::args[0].u, fake::player.lo);
    CHECK(Move::argument<Vec3>(2).distance(far) < 3.0F);
    CHECK(!isHidden[fake::player.lo]);
    CHECK(isHidden[Street::person(0).handle().lo]);
    test::frames(200);
    CHECK_EQUAL(Become::count, 2);
    CHECK_EQUAL(Become::args[1].u, fake::player.lo);
    CHECK_EQUAL(Wear::count, 0);
    CHECK(Street::isGone(Street::person(0)));
}

TEST(wearsAModelThatFitsLikeClothes) {
    openModelsAs(jason);
    chooseFrom(peopleGroup::men);
    CHECK_EQUAL(Become::count, 0);
    CHECK_EQUAL(Wear::count, 1);
}

TEST(returnsBeforeWearingAModelThatFits) {
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    chooseFrom(peopleGroup::men);
    CHECK_EQUAL(Become::count, 2);
    CHECK_EQUAL(Become::args[1].u, fake::player.lo);
    CHECK_EQUAL(Wear::count, 0);
    test::frames(40);
    CHECK(Wear::count > 0);
    CHECK_EQUAL(Wear::args[0].u, fake::player.lo);
}

TEST(goesFromOneWholeBodyToTheNext) {
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    chooseFrom(peopleGroup::men + 1);
    test::frames(60);
    CHECK_EQUAL(Become::count, 2);
    CHECK_EQUAL(Become::args[1].u, Street::person(1).handle().lo);
    CHECK_EQUAL(Wear::count, 0);
    CHECK(Street::isGone(Street::person(0)));
    makeHuman(1, medicWoman);
    test::frames(3);
    CHECK(isHidden[fake::player.lo]);

    CHECK(test::choose("Back to my character"));
    CHECK_EQUAL(Become::args[1].u, fake::player.lo);
    CHECK(!isHidden[fake::player.lo]);
}

TEST(thePlayerChoosesWhoseBodyItIs) {
    openModelsAs(jason);
    setBody("Always mine");
    chooseMainCharacter("Lucia Caminos");
    CHECK_EQUAL(Become::count, 0);
    CHECK_EQUAL(Wear::count, 1);

    openModelsAs(jason);
    setBody("Always theirs");
    chooseFrom(peopleGroup::men);
    CHECK_EQUAL(Become::count, 1);
    CHECK_EQUAL(Wear::count, 0);
    setBody("The one that fits");
}

namespace {

/* What the game knows about Jason, Lucia and one more. */
struct ModelInfo {
    uint32_t unknown = 0;
    uint32_t body = 0; /* what it is drawn with */
};

struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = 0;
    const uint64_t *models = nullptr;
    uint64_t unknown3 = 0;
    const uint32_t *places = nullptr;
    uint8_t unknown4[0x38] = {};
};

struct ModelList {
    const ModelInfo *const *start = nullptr;
    uint32_t stride = sizeof(void *);
    uint32_t room = 0;
};

constexpr uint32_t bodyOfJason = 1;
constexpr uint32_t bodyOfLucia = 2;
constexpr uint32_t bodyOfNobodyElse = 3;

void giveBody(uint64_t model, uint32_t drawnWith) {
    constexpr int32_t size = 3;
    static constexpr uint32_t places[size] = {1, 2, 3};
    static uint64_t models[size];
    static ModelInfo infos[size];
    static const ModelInfo *const pointers[size + 1] = {nullptr, &infos[0], &infos[1], &infos[2]};
    static ModelTable table;
    static ModelList list;
    models[0] = jason;
    models[1] = lucia;
    models[2] = model;
    infos[0].body = bodyOfJason;
    infos[1].body = bodyOfLucia;
    infos[2].body = drawnWith;
    table = {.count = size, .models = models, .places = places};
    list = {.start = pointers, .room = size + 1};
    test::put(addresses::modelTable, &table.buckets);
    test::put(addresses::modelList, &list);
    test::put(menu::values::archetypeDrawable, offsetof(ModelInfo, body));
}

} // namespace

TEST(wearsSomebodyOfTheStoryWithTheSameBody) {
    constexpr int32_t story = 1;
    const uint64_t somebody = peopleGroups[story].entries[0].id;
    CHECK(sexOf(somebody) == Sex::Unknown);
    for (const uint32_t drawnWith : {bodyOfJason, bodyOfLucia, bodyOfNobodyElse}) {
        for (const uint64_t own : {jason, lucia}) {
            openModelsAs(own);
            giveBody(somebody, drawnWith);
            chooseFrom(story);
            const bool isSame = drawnWith == (own == jason ? bodyOfJason : bodyOfLucia);
            CHECK_EQUAL(Become::count, isSame ? 0 : 1);
            CHECK_EQUAL(Wear::count, isSame ? 1 : 0);
        }
    }
}

TEST(showsTheOwnBodyInAScene) {
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    test::frames(3);
    const Handle made = body;
    CHECK(isHidden[fake::player.lo]);
    body = fake::player; /* as the game does it */
    test::frames(2);
    CHECK(!isHidden[fake::player.lo]);
    body = made;
    test::frames(2);
    CHECK(isHidden[fake::player.lo]);

    body = fake::player; /* and for good, such as for a save */
    test::frames(400);
    CHECK(!isHidden[fake::player.lo]);
    CHECK(Street::isGone(Street::person(0)));
    const int32_t before = Become::count;
    CHECK(test::choose("Back to my character"));
    CHECK_EQUAL(Become::count, before);
}

TEST(changesTheClothesOfAWholeBody) {
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    test::frames(60);
    CHECK(test::choose("Reset my outfit"));
    test::frames(60);
    CHECK_EQUAL(Wear::count, 1);
    CHECK_EQUAL(Wear::args[0].u, Street::person(0).handle().lo);

    CHECK(test::choose("Back to my character"));
    test::frames(100);
    CHECK_EQUAL(Wear::count, 1); /* their own clothes never went */
}

TEST(getsNoWholeBodyInAVehicle) {
    openModelsAs(jason);
    Street::sit(Player::current(), Street::addCar(), 0);
    chooseMainCharacter("Lucia Caminos");
    CHECK_EQUAL(Become::count, 0);
    CHECK_EQUAL(Wear::count, 0);
    CHECK(test::game.help.find("Get out of the vehicle") != std::string::npos);
}

TEST(getsTheWholeBodyBackAfterLoading) {
    openModelsAs(jason);
    CHECK(test::choose("Always play as the model I choose"));
    test::frames(400);
    CHECK_EQUAL(Become::count, 0);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    test::frames(200);
    CHECK_EQUAL(Become::count, 1);

    /* The game makes the player anew. */
    beInOwnBody();
    test::put(addresses::entityObject, +[](const Handle * /*entity*/) { return uintptr_t{0}; });
    test::frames(5);
    Street::use();
    Street::Entities::listAs(EntityKind::Person);
    test::frames(900);
    CHECK_EQUAL(Become::count, 2);
    CHECK_EQUAL(Become::args[1].u, Street::person(0).handle().lo);
    makeHuman(0, lucia);
    CHECK(test::choose("Back to my character"));
    test::frames(900);
    CHECK_EQUAL(Become::count, 3);
    CHECK(test::choose("Always play as the model I choose"));
    test::frames(3);
}

TEST(isTheOwnCharacterAgainAfterDyingAsAWholePerson) {
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    test::frames(130);
    test::Recorded<natives::entityHealth>::result = 0;
    test::frames(10);
    CHECK_EQUAL(Become::count, 1);
    test::Recorded<natives::entityHealth>::result = 100;
    test::frames(140);
    CHECK_EQUAL(Become::count, 2);
    CHECK_EQUAL(Become::args[1].u, fake::player.lo);
}

namespace {

bool isWalking;
float walked;

/* As Jason again, after Lucia. He walks when `isWalking`. */
void comeBack() {
    isWalking = false;
    walked = 0.0F;
    openModelsAs(jason);
    chooseMainCharacter("Lucia Caminos");
    makeHuman(0, lucia);
    Stop::use();
    test::put(
        natives::entityPosition, +[](NativeContext *context) {
            const Vec3 place = fake::playerPosition + Vec3{.x = walked};
            std::memcpy(context->result, &place, sizeof place);
        });
    CHECK(test::choose("Back to my character"));
    CHECK_EQUAL(Become::count, 2);
    test::frames(3);
    Stop::use(); /* the body that they left was stopped too */
}

void walk(int32_t frames) {
    constexpr float step = 0.05F;
    for (int32_t i = 0; i < frames; i++) {
        walked += isWalking ? step : 0.0F;
        test::frame();
    }
}

} // namespace

TEST(theOwnBodyStopsGoingHome) {
    comeBack();
    walk(20);
    CHECK_EQUAL(Stop::count, 0);

    /* They go on a moment after the player is back. */
    isWalking = true;
    walk(30);
    CHECK(Stop::count > 0);
    CHECK_EQUAL(Stop::args[0].u, fake::player.lo);
    isWalking = false;
    walk(15);
    const int32_t before = Stop::count;
    walk(30);
    CHECK_EQUAL(Stop::count, before);

    /* Later it is something else, such as a scene. */
    walk(100);
    isWalking = true;
    walk(100);
    CHECK_EQUAL(Stop::count, before);
}

TEST(attacksWhoIsInFrontOfAnAnimal) {
    openPage([] {
        Street::addPerson(fake::playerPosition - (Player::current().forward() * 2.0F));
        Street::addPerson(fake::playerPosition + (Player::current().forward() * 5.0F));
        setSpecies(0, human);
        setSpecies(1, human);
    });
    setPlayerSpecies(human);
    CHECK(test::choose("Attack with R2 as an animal"));
    pull(5);
    CHECK_EQUAL(Attack::count, 0);
    letGo();

    setPlayerSpecies(deer);
    pull(40);
    CHECK_EQUAL(Walk::count, 2);
    CHECK_EQUAL(Walk::args[0].u, Player::current().handle().lo);
    CHECK_EQUAL(Attack::count, 0);

    Street::place(1, fake::playerPosition + Vec3{.x = 1.0F});
    pull(30);
    CHECK_EQUAL(Attack::count, 1);
    CHECK_EQUAL(Attack::args[2].u, Street::person(1).handle().lo);
    CHECK_EQUAL(Harm::count, 0);
    pull(30);
    CHECK_EQUAL(Harm::count, 1);
    CHECK_EQUAL(Harm::args[0].u, Street::person(1).handle().lo);
    CHECK_EQUAL(Harm::args[2].u, 60);
    CHECK_EQUAL(Stop::count, 0);
    letGo();
    CHECK_EQUAL(Stop::count, 1);

    CHECK(test::choose("Attack with R2 as an animal"));
    pull(30);
    CHECK_EQUAL(Walk::count, 2);
    letGo();
}
