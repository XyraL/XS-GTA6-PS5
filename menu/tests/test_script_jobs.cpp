#include "check.hpp"
#include "fake_gfx.hpp"
#include "fake_street.hpp"
#include "fake_wardrobe.hpp"
#include "game.hpp"

#include "scripts/script.hpp"
#include "scripts/scripts.hpp"

#include <algorithm>
#include <cstring>
#include <string>

/* What scripts have for jobs: pictures on the screen, people who do as they are told, sirens, towing. */

using namespace ol;

namespace {

using Street = FakeStreet;

ScriptBox &box() {
    return test::game.host.shared->scripts;
}

scripts::Script &script() {
    for (scripts::Script &one : scripts::all) {
        if (one.isThere) {
            return one;
        }
    }
    check::fail(__FILE__, __LINE__, "there is no script");
    return scripts::all[0];
}

void place(const std::string &text) {
    ScriptBox::File &file = box().files[0];
    file = {};
    std::memcpy(file.name, "job", 4);
    file.size = static_cast<uint32_t>(text.size());
    std::memcpy(box().text, text.data(), text.size());
    box().count = 1;
    box().list = box().wanted;
}

/* On a street with a car in slot 1 and a person in slot 2, who are `car` and `man`. */
void runOnStreet(const std::string &text) {
    test::start("");
    test::frame();
    place("local car = world.spawnVehicle('Vapid Dominator', player.position() + vector3(0, 10, 0), 0)\n"
          "local man = world.spawnPerson('Police', player.position() + vector3(2, 0, 0))\n" +
          text);
    test::frames(2);
    Street::use();
    Street::addCar(); /* in slot 0, as the menu cannot find a new one there */
    test::putRest(needs<vehicleNeeds, personNeeds, Entity::removeNeeds, nearbyNeeds, Vehicle::seatNeeds,
                        Vehicle::engineNeeds, Person::followNeeds, natives::entityVelocity, natives::entityFreeze>);
    scripts::setOn(script(), true);
}

void finish() {
    test::frames(60);
    CHECK_EQUAL(std::string(script().problem), "");
}

void run(const std::string &text) {
    test::startWithoutHud();
    test::frame();
    place(text);
    test::frames(2);
    scripts::setOn(script(), true);
    test::frames(3);
    CHECK_EQUAL(std::string(script().problem), "");
}

uint64_t car() {
    return Street::Entities::handle(1).lo;
}

uint64_t man() {
    return Street::Entities::handle(2).lo;
}

/* The game calls somebody a second thing after the handle: each takes two places. */
template <NativeId id> using Call = test::Recorded<id>;

int32_t cornersShown() {
    int32_t corners = 0;
    for (const auto &[number, object] : fakeGfx.objects) {
        corners += object.corners;
    }
    return corners;
}

/* Whether the layer that all of it is on can be seen. */
bool isShown(const char *text) {
    for (const auto &[number, object] : fakeGfx.objects) {
        for (const uint64_t child : object.children) {
            if (fakeGfx.objects[child].html.find(text) != std::string::npos) {
                return !fakeGfx.objects[child].isHidden && !object.isHidden;
            }
        }
    }
    return false;
}

} // namespace

/* --- Pictures --------------------------------------------------------------------------------------- */

TEST(scriptsShowPictures) {
    run(R"(
        ui.start()
        ui.box(10, 20, 300, 100, 0x112233, 0.8, 12)
        ui.fade(10, 20, 300, 6, 0xFF0000, 0x0000FF)
        ui.circle(50, 50, 10, 0xFFFFFF)
        ui.ring(90, 50, 10, 14, 0, 270, 0xFFFFFF)
        ui.shape(0xFFFFFF, 1, 0, 0, 10, 0, 10, 10)
        ui.text('Unit 12', 40, 60, 30, 0xFFFFFF)
        ui.layer('front')
        ui.paragraph('Several words', 40, 90, 200, 80, 20)
        ui.digits('88', 100, 100, 40, 0xFF0000)
        ui.button('cross', 200, 100, 40)
        assert(ui.show())
    )");
    FakeMovie hud(FakeMovie::hudPath, 10);
    hud.render(FakeMovie::readyRenders);
    test::frame();
    hud.render(1);
    CHECK(isShown("Unit 12"));
    CHECK(isShown("Several words"));
    CHECK(cornersShown() > 3 + (14 * 6)); /* the ring has some, too */
    CHECK_EQUAL(fakeGfx.buttonIcons.size(), 1U);
    CHECK_EQUAL(fakeGfx.movedValues, 0);
    CHECK_EQUAL(fakeGfx.unreleasedTexts, 0);

    scripts::setOn(script(), false);
    test::frame();
    hud.render(1);
    CHECK(!isShown("Unit 12"));
    CHECK(!isShown("Several words"));
    hud.replaceWith(nullptr);
    hud.render(1);
}

TEST(aPictureStaysUntilTheNextOne) {
    run(R"(
        ui.start()
        ui.text('first', 40, 60)
        ui.text('second line', 40, 90)
        ui.show()
        SetTimeout(1000, function()
            ui.start()
            ui.text('after', 40, 60)
            ui.show()
        end)
        SetTimeout(3000, ui.hide)
    )");
    FakeMovie hud(FakeMovie::hudPath, 10);
    hud.render(FakeMovie::readyRenders);
    const auto pass = [&hud](int32_t frames) {
        for (int32_t i = 0; i < frames; i++) {
            test::game.clock += 100'000;
            test::frame();
            hud.render(1);
        }
    };
    pass(3);
    CHECK(isShown("first"));
    CHECK(isShown("second line"));
    pass(12);
    CHECK(isShown("after"));
    CHECK(!isShown("second line"));
    pass(20);
    CHECK(!isShown("after"));
    CHECK_EQUAL(std::string(script().problem), "");
    hud.replaceWith(nullptr);
    hud.render(1);
}

TEST(picturesHideBehindTheMenuAndWhenTheGameStops) {
    run("ui.start() ui.text('radar', 40, 60) ui.show()");
    FakeMovie hud(FakeMovie::hudPath, 10);
    hud.render(FakeMovie::readyRenders);
    test::frame();
    hud.render(1);
    CHECK(isShown("radar"));
    hud.render(30); /* without frames, as while the game is paused */
    CHECK(!isShown("radar"));
    test::frame();
    hud.render(1);
    CHECK(isShown("radar"));
    test::openMenu();
    hud.render(1);
    CHECK(!isShown("radar"));

    /* After a loaded save the HUD is a new one. */
    test::press(buttons::circle);
    test::frames(3);
    hud.render(1);
    CHECK(isShown("radar"));
    hud.replaceWith(nullptr);
    hud.render(1);
    FakeMovie next(FakeMovie::hudPath, 10);
    for (int32_t i = 0; i < FakeMovie::readyRenders + 5; i++) {
        test::frame();
        next.render(1);
    }
    CHECK(isShown("radar"));
    CHECK_EQUAL(fakeGfx.movedValues, 0);
    next.replaceWith(nullptr);
    next.render(1);
}

TEST(aPictureThatIsTooLargeIsAnError) {
    run(R"(
        ui.start()
        for i = 1, 240 do ui.box(0, 0, 10, 10, 0) end
        local fine, problem = pcall(ui.box, 0, 0, 10, 10, 0)
        assert(not fine and problem:find('240'), problem)
        ui.start()
        assert(not pcall(ui.text, ('x'):rep(5000), 0, 0))
        assert(not pcall(ui.shape, 0, 1, 0, 0, 1, 1))
        local corners = {}
        for i = 1, 64 do corners[i] = i end
        for i = 1, 15 do ui.shape(0, 1, table.unpack(corners)) end
        assert(not pcall(ui.shape, 0, 1, table.unpack(corners)))
    )");
}

/* --- People ----------------------------------------------------------------------------------------- */

TEST(scriptsTellPeopleWhatToDo) {
    using HandsUp = Call<menu::natives::pedHandsUp>;
    using Cuff = Call<menu::natives::pedCuff>;
    using Handcuffs = Call<menu::natives::pedHandcuffs>;
    using TurnTo = Call<menu::natives::pedTurnTo>;
    using GoTo = Call<menu::natives::pedGoTo>;
    using Beside = Call<menu::natives::pedKeepBeside>;
    using Stand = Call<menu::natives::pedStand>;
    using Do = Call<menu::natives::pedDo>;
    using Skip = Call<menu::natives::playerSkipPerson>;
    runOnStreet(R"(
        man:handsUp()
        man:cuff()
        man:face(player.entity())
        man:goTo(car, 3, 'run')
        man:stayBeside(player.entity(), -1.5, 0.5)
        man:stand(4)
        man:act('stand_write_notebook')
        man:hidePrompts()
        assert(not man:isCuffed())
        assert(man:isIdle() == false)
        player.entity():cuff() -- never the player
    )");
    HandsUp::use();
    Cuff::use();
    Handcuffs::use();
    TurnTo::use();
    GoTo::use();
    Beside::use();
    Stand::use();
    Do::use();
    Skip::use();
    finish();
    CHECK_EQUAL(HandsUp::args[0].u, man());
    CHECK_EQUAL(Cuff::count, 1);
    CHECK_EQUAL(Cuff::args[0].u, man());
    CHECK_EQUAL(Handcuffs::args[2].i, 1);
    CHECK_EQUAL(TurnTo::args[0].u, man());
    CHECK_EQUAL(GoTo::args[2].u, car());
    CHECK_EQUAL(GoTo::args[5].f, 3.0F);
    CHECK_EQUAL(GoTo::args[6].f, 2.0F);
    CHECK_EQUAL(Beside::argument<Vec3>(4).x, -1.5F);
    CHECK_EQUAL(Stand::args[2].i, 4000);
    CHECK_EQUAL(Do::args[2].u, textKeyOf("stand_write_notebook"));
    CHECK_EQUAL(Skip::args[1].u, man());
    CHECK_EQUAL(Skip::args[3].i, 1);
}

TEST(scriptsTellDriversWhatToDo) {
    using Park = Call<menu::natives::pedPark>;
    using Brake = Call<menu::natives::pedCarAction>;
    using Chase = Call<menu::natives::pedChase>;
    runOnStreet(R"(
        man:parkAt(vector3(1, 2, 3), 90) -- not yet
        man:chase(player.entity())
        assert(man:seat() == nil)
        assert(man:board(car, 1, 'walk'))
        man:enter(car, 0)
        assert(man:seat() == 0)
        assert(car:person(0) == man)
        man:parkAt(vector3(10, 20, 30), 270)
        man:brake(2)
        man:chase(player.entity())
        man:driveTo(vector3(50, 60, 70), 30, true)
    )");
    Park::use();
    Brake::use();
    Chase::use();
    test::put(
        menu::natives::vehiclePerson, +[](NativeContext *context) {
            const Handle person = Street::Entities::handle(2);
            std::memcpy(context->result, &person, sizeof person);
        });
    finish();
    CHECK_EQUAL(Park::count, 1);
    CHECK_EQUAL(Park::argument<Vec3>(4).y, 20.0F);
    CHECK_EQUAL(Brake::args[5].i, 2000);
    CHECK_EQUAL(Chase::count, 1);
    CHECK_EQUAL(Street::Enter::args[5].i, 0);
    CHECK_EQUAL(Street::DriveTo::args[7].i, 0x10003c);
}

/* --- Cars ------------------------------------------------------------------------------------------- */

TEST(scriptsStopCarsAndMakePeopleStagger) {
    using Drunk = Call<menu::natives::pedDrunk>;
    using Break = Call<menu::natives::vehicleBreak>;
    runOnStreet(R"(
        man:drunk()
        car:burstTyres()
        assert(player.looksAt() == nil) -- there is no camera on this street
        assert(player.looksAt(80) == nil)
        assert(not pcall(player.looksAt, 'far'))
    )");
    Drunk::use();
    Break::use();
    finish();
    CHECK_EQUAL(Drunk::count, 1);
    CHECK_EQUAL(Drunk::args[0].u, man());
    CHECK_EQUAL(Drunk::args[2].i, 1);
    CHECK_EQUAL(Drunk::args[3].f, 1.0F);
    CHECK(Break::count >= 1);
    CHECK_EQUAL(Break::args[0].u, car());
}

TEST(sirensStayOnUntilTheScriptEnds) {
    using Siren = Call<menu::natives::vehicleSiren>;
    using Mute = Call<menu::natives::vehicleMuteSiren>;
    using IsOn = Call<menu::natives::vehicleSirenOn>;
    using Light = Call<menu::natives::light>;
    runOnStreet("car:siren(true, true)");
    Siren::use();
    Mute::use();
    IsOn::use();
    Light::use();
    finish();
    CHECK_EQUAL(Siren::args[0].u, car());
    CHECK_EQUAL(Siren::args[2].i, 1);
    CHECK_EQUAL(Mute::args[2].i, 1);
    const int32_t before = Siren::count;
    for (int32_t i = 0; i < 30; i++) {
        test::game.clock += 100'000;
        test::frame();
    }
    CHECK(Siren::count > before); /* it was off again */
    CHECK(Light::count > 5);
    IsOn::result = 1;
    const int32_t lit = Siren::count;
    for (int32_t i = 0; i < 30; i++) {
        test::game.clock += 100'000;
        test::frame();
    }
    CHECK_EQUAL(Siren::count, lit);
    scripts::setOn(script(), false);
    CHECK_EQUAL(Siren::args[2].i, 0);
    const int32_t lights = Light::count;
    test::frames(20);
    CHECK_EQUAL(Light::count, lights);
}

TEST(towTrucksHaveOrangeLights) {
    using Siren = Call<menu::natives::vehicleSiren>;
    using Mute = Call<menu::natives::vehicleMuteSiren>;
    using Light = Call<menu::natives::light>;
    using Open = Call<menu::natives::vehicleOpenDoor>;
    using Shut = Call<menu::natives::vehicleShutDoor>;
    runOnStreet("car:beacon() car:hood() car:hood(false)");
    Siren::use();
    Mute::use();
    Light::use();
    Open::use();
    Shut::use();
    finish();
    CHECK_EQUAL(Siren::args[0].u, car());
    CHECK_EQUAL(Mute::args[2].i, 1); /* nobody hears it */
    CHECK_EQUAL(Open::args[2].i, 4);
    CHECK_EQUAL(Shut::args[2].i, 4);
    for (int32_t i = 0; i < 10; i++) {
        test::game.clock += 100'000;
        test::frame();
    }
    CHECK(Light::count > 2);
    CHECK_EQUAL(Light::args[2].i, 255);
    CHECK_EQUAL(Light::args[3].i, 120);
    CHECK_EQUAL(Light::args[4].i, 10);
    scripts::setOn(script(), false);
    CHECK_EQUAL(Siren::args[2].i, 0);
}

TEST(scriptsAttachOneToAnother) {
    using Attach = Call<menu::natives::entityAttach>;
    using Detach = Call<menu::natives::entityDetach>;
    runOnStreet(R"(
        local truck = world.spawnVehicle('Vapid Dominator', player.position() + vector3(20, 0, 0))
        assert(car:attachTo(truck, 0, -6, 1, 10, 180))
        assert(not car:attachTo(car))
        assert(not player.entity():attachTo(car))
        car:detach()
        local width, length, height = car:size()
        assert(width and length and height)
        assert(car:upright() == 1.0, car:upright())
    )");
    Attach::use();
    Detach::use();
    finish();
    CHECK_EQUAL(Attach::count, 1);
    CHECK_EQUAL(Attach::args[0].u, car());
    CHECK_EQUAL(Attach::args[2].u, Street::Entities::handle(3).lo);
    CHECK_EQUAL(Attach::argument<Vec3>(5).y, -6.0F);
    CHECK_EQUAL(Attach::argument<Vec3>(7).x, 10.0F);
    CHECK_EQUAL(Attach::argument<Vec3>(7).z, 180.0F);
    CHECK_EQUAL(Detach::count, 1);
}

TEST(theRadarFindsWhatIsAhead) {
    runOnStreet(R"(
        world.spawnVehicle('Vapid Dominator', player.position() + vector3(1, 40, 0)):plate('FAR')
        world.spawnVehicle('Vapid Dominator', player.position() + vector3(0, 25, 0))
        world.spawnVehicle('Vapid Dominator', player.position() + vector3(0, -20, 0))
        world.spawnVehicle('Vapid Dominator', player.position() + vector3(60, 30, 0))
        Wait(500)
        local list = car:ahead(80)
        assert(#list == 2, #list)
        assert(car:distanceTo(list[1]) < car:distanceTo(list[2]))
        assert(#car:ahead(80, true) == 2, #car:ahead(80, true)) -- the one at the start, too
        assert(#car:ahead(20) == 1)
    )");
    finish();
}

TEST(newCarsCanLookLikeTheMakersMeantThem) {
    runOnStreet(R"(
        world.spawnVehicle('Vapid Dominator', player.position(), 0, 'one_main/one_blue')
        world.spawnVehicle('Vapid Dominator', player.position(), 0, 'one_main')
        world.spawnVehicle('Vapid Dominator', player.position(), 0, '=whole')
        world.spawnVehicle('Vapid Dominator', player.position(), 0, ('x'):rep(90) .. '/' .. ('y'):rep(300))
        assert(not pcall(world.spawnVehicle, 'Vapid Dominator', player.position(), 0, {}))
    )");
    test::frames(200);
    CHECK_EQUAL(std::string(script().problem), "");
}

/* --- The player and the road ------------------------------------------------------------------------ */

TEST(onDutyNothingIsACrime) {
    using Crimes = Call<menu::natives::crimesIgnore>;
    using Police = Call<menu::natives::policeIgnore>;
    runOnStreet("player.onDuty(true) SetTimeout(20000, function() player.onDuty(false) end)");
    Crimes::use();
    Police::use();
    finish();
    CHECK_EQUAL(Police::args[2].i, 1);
    const int32_t before = Crimes::count;
    test::frames(5);
    CHECK_EQUAL(Crimes::count, before + 5); /* the game forgets it after each frame */
    scripts::setOn(script(), false);
    CHECK_EQUAL(Police::args[2].i, 0);
    test::frames(5);
    CHECK_EQUAL(Crimes::count, before + 5);
}

TEST(scriptsKeepButtonsFromTheGame) {
    run(R"(
        CreateThread(function()
            while true do Wait(0) input.hide('cross', 'l2') end
        end)
    )");
    test::frame();
    constexpr uint32_t both = buttons::cross | buttons::l2;
    CHECK_EQUAL(test::frame(both | buttons::r2), both);
    scripts::setOn(script(), false);
    test::frames(2);
    CHECK_EQUAL(test::frame(both), 0U);
}

TEST(roadsComeWithTheirDirection) {
    static bool isThere;
    isThere = true;
    runOnStreet(R"(
        local place, heading = world.roadAt(player.position())
        assert(place and math.abs(place.x - player.position().x - 5) < 0.1, tostring(place))
        assert(math.abs(heading - 90) < 0.1 or math.abs(heading + 270) < 0.1, heading)
        assert(world.roadAt(vector3(9000, 9000, 0)) == nil)
        assert(world.pavement(player.position()))
        assert(world.isLoaded(player.position()) == false)
        assert(player.area() == '')
        notify('done')
    )");
    test::put(
        menu::natives::roadNode, +[](NativeContext *context) {
            Vec3 position;
            std::memcpy(&position, context->args, sizeof position);
            position.x += position.x > 5000.0F ? 9000.0F : 5.0F;
            std::memcpy(context->args[2].p, &position, sizeof position);
            const float heading = 90.0F;
            std::memcpy(context->args[3].p, &heading, sizeof heading);
            context->result[0].u = isThere ? 1 : 0;
        });
    finish();
    CHECK(test::game.help.find("done") != std::string::npos);
}

/* --- Room for a car --------------------------------------------------------------------------------- */

namespace {

/* Flat ground at the feet of the player, with a wall to the north and a step to the east. */
struct FakeYard {
    static inline Vec3 from;
    static inline Vec3 to;
    static inline bool hasRoad;
    static inline int32_t rays;

    static void use(bool withRoad) {
        hasRoad = withRoad;
        rays = 0;
        test::put(
            natives::rayStart, +[](NativeContext *context) {
                std::memcpy(&from, &context->args[0], sizeof from);
                std::memcpy(&to, &context->args[2], sizeof to);
                rays++;
                context->result[0].u = 1;
            });
        test::put(natives::rayResult, answer);
        test::put(
            menu::natives::roadNode, +[](NativeContext *context) {
                const Vec3 road = fake::playerPosition + Vec3{.x = -20.0F};
                const float heading = 0.0F;
                std::memcpy(context->args[2].p, &road, 12);
                std::memcpy(context->args[3].p, &heading, sizeof heading);
                context->result[0].u = hasRoad ? 1 : 0;
            });
    }

  private:
    static void answer(NativeContext *context) {
        const Vec3 player = fake::playerPosition;
        const float ground = player.z - 1.0F + (to.x > player.x + 4.0F ? 0.8F : 0.0F);
        const bool goesDown = from.x == to.x && from.y == to.y && from.z > to.z;
        const float wall = player.y + 4.0F;
        const bool isInWall = !goesDown && (from.y > wall) != (to.y > wall);
        const int32_t hit = goesDown || isInWall ? 1 : 0;
        const Vec3 end = goesDown ? Vec3{.x = to.x, .y = to.y, .z = ground} : to;
        std::memcpy(context->args[1].p, &hit, sizeof hit);
        std::memcpy(context->args[2].p, &end, sizeof end);
        context->result[0].u = 2;
    }
};

} // namespace

TEST(aCarFindsRoomByTheRoad) {
    runOnStreet(R"(
        local me = player.position()
        local place, heading, isByRoad = world.carPlace(7)
        assert(place and isByRoad, tostring(place))
        assert(math.abs(place.x - me.x + 7) < 0.1 and math.abs(place.y - me.y) < 0.1, tostring(place)) -- where the road is
        assert(math.abs(place.z - me.z + 1) < 0.01, place.z)
        assert(math.abs(heading) < 0.1 or math.abs(heading - 360) < 0.1, heading) -- along the road
        assert(not world.isClear(me, me + vector3(0, 9, 0)))
        assert(world.isClear(me, me + vector3(0, -9, 0)))
        assert(not pcall(world.carPlace, 'near'))
    )");
    FakeYard::use(true);
    finish();
    CHECK(FakeYard::rays > 10);
}

TEST(aCarStaysAwayFromWallsAndSteps) {
    runOnStreet(R"(
        local me = player.position()
        for metres = 5, 11, 2 do
            local place, heading, isByRoad = world.carPlace(metres)
            assert(place and not isByRoad)
            assert(place.y + 1 < me.y + 4 and math.abs(place.x - me.x - 4) > 1.2, tostring(place - me))
        end
    )");
    FakeYard::use(false);
    finish();
}

/* --- Clothes and gear ------------------------------------------------------------------------------- */

TEST(scriptsPutAUniformOnThePlayer) {
    enum PieceId : uint32_t { Tee = 20, Shirt = 21, Chinos = 30, Slacks = 31, Gloves = 40, Watch = 50, Cap = 60 };
    runOnStreet(R"(
        local own = player.clothes()
        assert(#own == 4 * 6 and not own:find('[^%w._]'), own)
        assert(player.clothesPart('hat') == nil)
        assert(not player.wearClothes('nonsense') and not player.wearClothes(''))
        assert(not pcall(player.wearClothesOf, 'Police', 'shoes'))
        assert(player.wearClothesOf('Police', 'gloves'))
        assert(player.isDressing())
        while player.isDressing() do Wait(100) end
        local _, problem = player.isDressing()
        assert(problem == nil, problem)
        assert(player.clothesPart('hat') == true and player.clothesPart('gloves') == false and player.clothesPart('vest') == nil)
        notify('dressed')
        Wait(2000)
        assert(player.clothesPart('hat', false) == false)
        Wait(2000)
        notify('no hat')
        Wait(2000)
        assert(player.wearClothes(own))
        Wait(1000)
        notify('own')
    )");
    test::FakeWardrobe wardrobe;
    for (const auto &[id, slot] :
         std::initializer_list<std::pair<uint32_t, ClothesSlot>>{{Tee, ClothesSlot::TShirts},
                                                                 {Shirt, ClothesSlot::Shirts},
                                                                 {Chinos, ClothesSlot::Trousers},
                                                                 {Slacks, ClothesSlot::Trousers},
                                                                 {Gloves, ClothesSlot::Gloves},
                                                                 {Watch, ClothesSlot::Watches},
                                                                 {Cap, ClothesSlot::Hats}}) {
        wardrobe.sell(id, slot, test::FakeWardrobe::men);
    }
    wardrobe.wear({Tee, Chinos, Watch});
    wardrobe.dressOthers({Shirt, Slacks, Gloves, Cap});
    test::put(natives::outfitLoaded, +[](NativeContext *context) { context->result[0].u = 1; });
    test::putRest(needs<natives::entityVisible, natives::entityKeep, menu::natives::pedIgnoreEvents>);
    const auto waitFor = [](const char *text) {
        for (int32_t i = 0; i < 200 && test::game.help != text; i++) {
            test::game.clock += 100'000;
            test::frame();
        }
        CHECK_EQUAL(test::game.help, text);
        CHECK_EQUAL(std::string(script().problem), "");
    };
    waitFor("dressed");
    CHECK((wardrobe.worn() == std::vector<uint32_t>{Shirt, Slacks, Watch, Cap}));
    CHECK(Street::isGone(Street::person(3))); /* whose clothes these are */
    waitFor("no hat");
    CHECK((wardrobe.worn() == std::vector<uint32_t>{Shirt, Slacks, Watch}));
    waitFor("own");
    CHECK((wardrobe.worn() == std::vector<uint32_t>{Tee, Chinos, Watch}));
}
