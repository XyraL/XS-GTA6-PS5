#include "animations/clip.hpp"
#include "common/fight.hpp"
#include "common/fixed_list.hpp"
#include "common/road_map.hpp"
#include "scripts/script.hpp"
#include "teleport/teleport.hpp"
#include "vehicle/devices.hpp"
#include "vehicle/plate.hpp"

/* What scripts need for jobs with other people and their cars, such as the police: handcuffs, traffic stops, flashing
 * lights, and towing. */

using namespace ol;

namespace scripts {

namespace {

constexpr int32_t untilStopped = -1;
constexpr float milliseconds = 1000.0F;

bool isYes(uint32_t answer) {
    return (answer & 1U) != 0;
}

bool isPlayer(const Entity &entity) {
    return entity == static_cast<const Entity &>(Player::current());
}

constexpr const char *paceNames[] = {"walk", "run", "sprint", nullptr};

float paceAt(lua_State *state, int index) {
    return static_cast<float>(checkName(state, index, paceNames, "walk") + 1);
}

/* --- People on foot --------------------------------------------------------------------------------- */

/* They look at somebody meanwhile, at the player when nobody is given. */
int raiseHands(lua_State *state) {
    const Person person = personAt(state, 1);
    const Entity towards = lua_isnoneornil(state, 2) ? Entity(Player::current()) : checkEntity(state, 2);
    if (person && towards) {
        menu::natives::pedHandsUp.call(person, untilStopped, towards, untilStopped, 0);
    }
    return 0;
}

bool isInHandcuffs(const Person &person) {
    return person && isYes(menu::natives::pedIsCuffed.call<uint32_t>(person));
}

int handcuff(lua_State *state) {
    const Person person = personAt(state, 1);
    const bool on = switchAt(state, 2);
    if (!person || isPlayer(person)) {
        return 0;
    }
    if (!on) {
        menu::natives::pedUncuff.call(person);
        menu::natives::pedHandcuffs.call(person, false, false);
        return 0;
    }
    menu::natives::pedCuff.call(person);
    if (!isInHandcuffs(person)) {
        menu::natives::pedHandcuffs.call(person, true, false);
    }
    return 0;
}

int isCuffed(lua_State *state) {
    lua_pushboolean(state, isInHandcuffs(personAt(state, 1)) ? 1 : 0);
    return 1;
}

int face(lua_State *state) {
    constexpr int32_t longest = 2500; /* milliseconds */
    constexpr float usual = -1.0F;
    const Person person = personAt(state, 1);
    const Entity towards = checkEntity(state, 2);
    if (person && towards) {
        menu::natives::pedTurnTo.call(person, towards, longest, usual, usual, usual);
    }
    return 0;
}

/* To somebody or something, also when that moves: who, how close, pace */
int goTo(lua_State *state) {
    constexpr float usual = 1.5F; /* metres */
    constexpr float farthest = 50.0F;
    const Person person = personAt(state, 1);
    const Entity target = checkEntity(state, 2);
    const float metres = numberOr(state, 3, usual, 0.0F, farthest);
    const float pace = paceAt(state, 4);
    if (person && target) {
        menu::natives::pedGoTo.call(person, target, untilStopped, metres, pace);
    }
    return 0;
}

/* Walks along: with whom, metres to the right, metres ahead, pace */
int stayBeside(lua_State *state) {
    constexpr float closeEnough = 0.6F; /* metres */
    constexpr float farthest = 20.0F;
    const Person person = personAt(state, 1);
    const Entity leader = checkEntity(state, 2);
    const Vec3 offset = {.x = numberOr(state, 3, 1.0F, -farthest, farthest),
                         .y = numberOr(state, 4, 0.0F, -farthest, farthest)};
    const float pace = paceAt(state, 5);
    if (person && leader) {
        menu::natives::pedKeepBeside.call(person, leader, offset, pace, untilStopped, closeEnough, true, false, false,
                                          false, false);
    }
    return 0;
}

int stand(lua_State *state) {
    constexpr float longest = 3600.0F; /* seconds */
    constexpr float usual = 60.0F;
    const Person person = personAt(state, 1);
    const float time = numberOr(state, 2, usual, 0.0F, longest);
    if (person) {
        menu::natives::pedStand.call(person, static_cast<int32_t>(time * milliseconds));
    }
    return 0;
}

/* Something that people do in the street, by the name that the game has for it. One it does not know does nothing. */
int act(lua_State *state) {
    constexpr float anyTime = -1.0F;
    const Person person = personAt(state, 1);
    const char *const what = luaL_checkstring(state, 2);
    if (person) {
        menu::natives::pedDo.call(person, textKeyOf(what), untilStopped, 1, 0, anyTime, 0);
    }
    return 0;
}

/* An animation: its file, the clip in it, whether it goes on and on. False while the file loads. */
int play(lua_State *state) {
    constexpr float blend = 0.3F; /* seconds */
    const Person person = personAt(state, 1);
    const Clip clip = {.file = textKeyOf(luaL_checkstring(state, 2)), .name = textKeyOf(luaL_checkstring(state, 3))};
    const bool isLoaded = isYes(menu::natives::animationLoaded.call<uint32_t>(clip.file));
    if (!isLoaded) {
        menu::natives::animationLoad.call(clip.file);
    } else if (person) {
        clip.play(person, blend, lua_toboolean(state, 4) != 0);
    }
    lua_pushboolean(state, isLoaded ? 1 : 0);
    return 1;
}

int isIdle(lua_State *state) {
    constexpr int32_t anyTask = 0;
    constexpr int32_t none = 7;
    constexpr int32_t finished = 8;
    const Person person = personAt(state, 1);
    const auto status = menu::natives::pedTaskStatus.call<int32_t>(person, anyTask, true);
    lua_pushboolean(state, !person || status == none || status == finished ? 1 : 0);
    return 1;
}

int isDown(lua_State *state) {
    const Person person = personAt(state, 1);
    lua_pushboolean(state, person && isYes(menu::natives::pedIsDown.call<uint32_t>(person)) ? 1 : 0);
    return 1;
}

/* They sway and stumble. */
int actDrunk(lua_State *state) {
    const Person person = personAt(state, 1);
    const bool on = switchAt(state, 2);
    if (person) {
        menu::natives::pedDrunk.call(person, on, on ? 1.0F : 0.0F);
    }
    return 0;
}

/* The game offers the player nothing to do with them. */
int hidePrompts(lua_State *state) {
    const Person person = personAt(state, 1);
    const bool on = switchAt(state, 2);
    if (person && !isPlayer(person)) {
        const auto number = menu::natives::playerNumber.call<int32_t>();
        menu::natives::playerSkipPerson.call(number, person, on);
    }
    return 0;
}

/* --- People in cars --------------------------------------------------------------------------------- */

constexpr int32_t mostSeats = 30;

/* Walks there, opens the door and gets in: car, seat, pace */
int board(lua_State *state) {
    const Person person = personAt(state, 1);
    const Vehicle car = vehicleAt(state, 2);
    const int32_t seat = integerOr(state, 3, 0, 0, mostSeats) + seats::driver;
    const auto pace = static_cast<int32_t>(paceAt(state, 4));
    const bool isFree = person && car && seat < car.seatCount() + seats::driver && car.isSeatFree(seat);
    if (isFree) {
        menu::natives::pedEnterVehicle.call(person, car, untilStopped, seat, pace, 1);
    }
    lua_pushboolean(state, isFree ? 1 : 0);
    return 1;
}

/* 0 for the driver, and nil outside of a car. */
int seatOf(lua_State *state) {
    const Person person = personAt(state, 1);
    if (person && person.vehicle()) {
        lua_pushinteger(state, menu::natives::pedSeat.call<int32_t>(person) - seats::driver);
    } else {
        lua_pushnil(state);
    }
    return 1;
}

Vehicle drivenBy(const Person &person) {
    const bool drives = person && menu::natives::pedSeat.call<int32_t>(person) == seats::driver;
    return drives ? person.vehicle() : Vehicle();
}

/* At the side of the road: place, heading */
int parkAt(lua_State *state) {
    constexpr int32_t pullOver = 3;
    constexpr float anyAngle = 60.0F; /* degrees */
    constexpr float most = 720.0F;
    const Person person = personAt(state, 1);
    const Vec3 place = checkPlace(state, 2);
    const float heading = withinTurn(checkNumber(state, 3, -most, most) * degree) / degree;
    if (const Vehicle car = drivenBy(person)) {
        menu::natives::pedPark.call(person, car, place, heading, pullOver, anyAngle, true);
    }
    return 0;
}

int brake(lua_State *state) {
    constexpr int32_t toBrake = 1;
    constexpr float usual = 3.0F; /* seconds */
    constexpr float longest = 600.0F;
    const Person person = personAt(state, 1);
    const float time = numberOr(state, 2, usual, 0.0F, longest);
    if (const Vehicle car = drivenBy(person)) {
        menu::natives::pedCarAction.call(person, car, toBrake, static_cast<int32_t>(time * milliseconds));
    }
    return 0;
}

int chase(lua_State *state) {
    const Person person = personAt(state, 1);
    const Entity target = checkEntity(state, 2);
    if (drivenBy(person) && target) {
        menu::natives::pedChase.call(person, target, 0);
    }
    return 0;
}

int personIn(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    const int32_t seat = integerOr(state, 2, 0, 0, mostSeats) + seats::driver;
    if (car && seat < car.seatCount() + seats::driver) {
        pushEntity(state, menu::natives::vehiclePerson.call<Person>(car, seat));
    } else {
        lua_pushnil(state);
    }
    return 1;
}

/* --- Cars ------------------------------------------------------------------------------------------- */

int plateText(lua_State *state) {
    char text[plate::longest + 1] = {};
    if (const Vehicle car = vehicleAt(state, 1)) {
        plate::read(car, text);
    }
    lua_pushstring(state, text);
    return 1;
}

int hold(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (car) {
        menu::natives::entityHold.call(car, on);
    }
    return 0;
}

int hazardLights(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (car) {
        menu::natives::vehicleIndicator.call(car, 0, on, 0);
        menu::natives::vehicleIndicator.call(car, 1, on, 0);
    }
    return 0;
}

int burstTyres(lua_State *state) {
    if (const Vehicle car = vehicleAt(state, 1)) {
        devices::burstTyres(car);
    }
    return 0;
}

int searchlight(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (car) {
        menu::natives::vehicleSearchlight.call(car, on, 0);
    }
    return 0;
}

int moveDoor(lua_State *state, int32_t door) {
    const Vehicle car = vehicleAt(state, 1);
    const bool open = switchAt(state, 2);
    if (car && open) {
        menu::natives::vehicleOpenDoor.call(car, door, 0, 0);
    } else if (car) {
        menu::natives::vehicleShutDoor.call(car, door, 0, 0);
    }
    return 0;
}

int hood(lua_State *state) {
    constexpr int32_t door = 4;
    return moveDoor(state, door);
}

int trunk(lua_State *state) {
    constexpr int32_t door = 5;
    return moveDoor(state, door);
}

/* Its width, length and height in metres. */
int sizeOf(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    const Bounds bounds = entity ? propBounds(entity) : Bounds();
    const Vec3 size = bounds.max - bounds.min;
    lua_pushnumber(state, size.x);
    lua_pushnumber(state, size.y);
    lua_pushnumber(state, size.z);
    return 3;
}

/* From 1, when it stands on its wheels, to -1 when it lies on its roof. */
int upright(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    const Vec3 right = entity.right();
    const Vec3 ahead = entity.forward();
    lua_pushnumber(state, (right.x * ahead.y) - (right.y * ahead.x));
    return 1;
}

/* Onto another one: which, metres to the right, ahead and up between their middles, degrees that its nose is up,
 * degrees that it is turned to the left */
int attachTo(lua_State *state) {
    constexpr int32_t noPart = -1;
    constexpr int32_t usualOrder = 2;
    constexpr float farthest = 30.0F;
    constexpr float steepest = 90.0F;
    constexpr float around = 360.0F;
    const Entity load = checkEntity(state, 1);
    const Entity carrier = checkEntity(state, 2);
    const Vec3 offset = {.x = numberOr(state, 3, 0.0F, -farthest, farthest),
                         .y = numberOr(state, 4, 0.0F, -farthest, farthest),
                         .z = numberOr(state, 5, 0.0F, -farthest, farthest)};
    const Vec3 turn = {.x = numberOr(state, 6, 0.0F, -steepest, steepest),
                       .z = numberOr(state, 7, 0.0F, -around, around)};
    const bool can = load && carrier && load != carrier && !isPlayer(load);
    if (can) {
        menu::natives::entityAttach.call(load, carrier, noPart, offset, turn, false, false, false, false, usualOrder);
    }
    lua_pushboolean(state, can ? 1 : 0);
    return 1;
}

int detach(lua_State *state) {
    if (const Entity load = checkEntity(state, 1)) {
        menu::natives::entityDetach.call(load, true, true);
    }
    return 0;
}

/* The vehicles in front of it or behind it, the nearest first: metres, whether behind */
int ahead(lua_State *state) {
    constexpr int32_t most = 8;
    constexpr float farthest = 250.0F;
    constexpr float usual = 100.0F;
    static struct {
        Entity from;
        Vec3 way;
        float range;
        FixedList<Entity, most> found;
        float distances[most];
    } search;
    const Entity from = checkEntity(state, 1);
    const float range = numberOr(state, 2, usual, 1.0F, farthest);
    const float side = lua_toboolean(state, 3) != 0 ? -1.0F : 1.0F;
    search.from = from;
    search.way = from.forward().horizontal().normalized() * side;
    search.range = range;
    search.found.clear();
    if (from) {
        eachNear(EntityKind::Vehicle, range + from.distanceTo(Player::current()), [](const Entity &entity) {
            constexpr float lane = 5.0F;   /* metres to each side */
            constexpr float widens = 0.1F; /* for each metre ahead */
            const Vec3 between = (entity.position() - search.from.position()).horizontal();
            const float straight = between.dot(search.way);
            const float aside = (between - (search.way * straight)).length();
            if (entity == search.from || entity.kind() != EntityKind::Vehicle || straight < 2.0F ||
                straight > search.range || aside > lane + (straight * widens)) {
                return;
            }
            int32_t place = search.found.size();
            while (place > 0 && search.distances[place - 1] > straight) {
                place--;
            }
            if (place >= most) {
                return;
            }
            if (search.found.isFull()) {
                search.found.remove(most - 1);
            }
            for (int32_t i = search.found.size(); i > place; i--) {
                search.distances[i] = search.distances[i - 1];
            }
            search.found.insert(place, entity);
            search.distances[place] = straight;
        });
    }
    lua_createtable(state, search.found.size(), 0);
    int32_t listed = 0;
    for (const Entity &entity : search.found) {
        pushEntity(state, entity);
        lua_rawseti(state, -2, ++listed);
    }
    return 1;
}

/* --- Red and blue ----------------------------------------------------------------------------------- */

/* A vehicle whose siren a script switched on. */
struct Lit {
    const Script *owner = nullptr;
    Vehicle car;
    bool isQuiet = false;
    bool isAmber = false;  /* a tow truck or something like it */
    int64_t checkedAt = 0; /* on the clock of the scripts */
};

FixedList<Lit, 12> lit;

void switchSiren(const Lit &each, bool on) {
    menu::natives::vehicleSiren.call(each.car, on);
    menu::natives::vehicleMuteSiren.call(each.car, on && each.isQuiet);
    menu::natives::vehicleSirenAlone.call(each.car, on);
}

void forgetLit(const Vehicle &car) {
    for (int32_t i = lit.size() - 1; i >= 0; i--) {
        if (!lit[i].car || lit[i].car == car) {
            lit.remove(i);
        }
    }
}

void light(const Lit &next, bool on) {
    forgetLit(next.car);
    switchSiren(next, on);
    if (on) {
        if (lit.isFull()) {
            lit.remove(0);
        }
        lit.add(next);
    }
}

/* on, and whether only the lights flash */
int setSiren(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (car) {
        light({.owner = &scriptOf(state), .car = car, .isQuiet = lua_toboolean(state, 3) != 0, .checkedAt = now()}, on);
    }
    return 0;
}

int setBeacon(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (car) {
        light({.owner = &scriptOf(state), .car = car, .isQuiet = true, .isAmber = true, .checkedAt = now()}, on);
    }
    return 0;
}

int isSirenOn(lua_State *state) {
    const Vehicle car = vehicleAt(state, 1);
    lua_pushboolean(state, car && isYes(menu::natives::vehicleSirenOn.call<uint32_t>(car)) ? 1 : 0);
    return 1;
}

/* The game turns it off now and then, such as when nobody sits at the wheel. */
void keepSirenOn(Lit &each) {
    constexpr int64_t between = 1500;
    constexpr int32_t fullAlarm = 5;
    if (now() - each.checkedAt < between) {
        return;
    }
    each.checkedAt = now();
    if (menu::natives::vehicleSirenOn.isKnown() && !isYes(menu::natives::vehicleSirenOn.call<uint32_t>(each.car))) {
        switchSiren(each, true);
        menu::natives::vehicleSirenState.call(each.car, fullAlarm, 0, 0);
    }
}

/* What the lamps throw on the street around it: red on the left and blue on the right, one after the other, or orange
 * on both sides. The lamps of the game alone are hard to see on some vehicles. */
void shine(const Vehicle &car, int32_t number, bool isAmber) {
    constexpr float reach = 130.0F;     /* metres */
    constexpr int64_t stepLength = 110; /* milliseconds */
    constexpr int64_t inRound = 4;
    constexpr float aside = 1.1F; /* metres */
    constexpr float overRoof = 1.5F;
    constexpr float range = 13.0F;
    constexpr float strength = 10.0F;
    const int64_t step = ((now() / stepLength) + number) % inRound;
    if (car.distanceTo(Player::current()) > reach || step == 1 || step == 3) {
        return; /* dark in between */
    }
    const bool isLeft = step == 0;
    const Vec3 right = car.right().horizontal().normalized();
    const Vec3 lamp = car.position() + (right * (isLeft ? -aside : aside)) + Vec3{.z = overRoof};
    if (isAmber) {
        menu::natives::light.call(lamp, 255, 120, 10, range, strength);
    } else {
        menu::natives::light.call(lamp, isLeft ? 255 : 20, 25, isLeft ? 25 : 255, range, strength);
    }
}

void updateLit() {
    for (int32_t i = lit.size() - 1; i >= 0; i--) {
        if (!lit[i].car) {
            lit.remove(i);
            continue;
        }
        keepSirenOn(lit[i]);
        shine(lit[i].car, i, lit[i].isAmber);
    }
}

constexpr luaL_Reg methods[] = {
    {"handsUp", gameFunction<raiseHands>},
    {"cuff", gameFunction<handcuff>},
    {"isCuffed", gameFunction<isCuffed>},
    {"face", gameFunction<face>},
    {"goTo", gameFunction<goTo>},
    {"stayBeside", gameFunction<stayBeside>},
    {"stand", gameFunction<stand>},
    {"act", gameFunction<act>},
    {"play", gameFunction<play>},
    {"isIdle", gameFunction<isIdle>},
    {"isDown", gameFunction<isDown>},
    {"drunk", gameFunction<actDrunk>},
    {"hidePrompts", gameFunction<hidePrompts>},
    {"board", gameFunction<board>},
    {"seat", gameFunction<seatOf>},
    {"parkAt", gameFunction<parkAt>},
    {"brake", gameFunction<brake>},
    {"chase", gameFunction<chase>},

    {"person", gameFunction<personIn>},
    {"plateText", gameFunction<plateText>},
    {"hold", gameFunction<hold>},
    {"hazards", gameFunction<hazardLights>},
    {"searchlight", gameFunction<searchlight>},
    {"hood", gameFunction<hood>},
    {"trunk", gameFunction<trunk>},
    {"burstTyres", gameFunction<burstTyres>},
    {"siren", gameFunction<setSiren>},
    {"isSirenOn", gameFunction<isSirenOn>},
    {"beacon", gameFunction<setBeacon>},
    {"ahead", gameFunction<ahead>},

    {"size", gameFunction<sizeOf>},
    {"upright", gameFunction<upright>},
    {"attachTo", gameFunction<attachTo>},
    {"detach", gameFunction<detach>},
    {nullptr, nullptr},
};

/* --- The world and the player ----------------------------------------------------------------------- */

/* The place and the heading of the traffic there, or nil. */
int pushRoad(lua_State *state, const RoadPlace &road) {
    if (!road) {
        lua_pushnil(state);
        return 1;
    }
    pushVector(state, road.position);
    lua_pushnumber(state, headingOf(road.forward));
    return 2;
}

/* The nearest one to a place. */
int findRoadAt(lua_State *state) {
    return pushRoad(state, roadAt(checkPlace(state, 1)));
}

/* Along a road and around its bends: from where, heading, metres */
int findRoadAhead(lua_State *state) {
    constexpr float most = 720.0F;
    constexpr float farthest = 350.0F; /* metres */
    const Vec3 place = checkPlace(state, 1);
    const Vec3 way = directionOf(checkNumber(state, 2, -most, most));
    return pushRoad(state, followRoad(place, way, checkNumber(state, 3, 1.0F, farthest)));
}

/* At the side of a road near a place. */
int findParking(lua_State *state) {
    return pushRoad(state, parkingNear(checkPlace(state, 1)));
}

/* Where people walk, near a place. */
int findPavement(lua_State *state) {
    pushVector(state, pavementNear(checkPlace(state, 1)));
    return 1;
}

int isLoaded(lua_State *state) {
    const Vec3 place = checkPlace(state, 1);
    menu::natives::groundRequest.call(place);
    lua_pushboolean(state, isYes(menu::natives::groundLoaded.call<uint32_t>(place)) ? 1 : 0);
    return 1;
}

constexpr luaL_Reg worldFunctions[] = {
    {"roadAt", gameFunction<findRoadAt>},   {"roadAhead", gameFunction<findRoadAhead>},
    {"parking", gameFunction<findParking>}, {"pavement", gameFunction<findPavement>},
    {"isLoaded", gameFunction<isLoaded>},   {nullptr, nullptr},
};

int areaOfPlayer(lua_State *state) {
    lua_pushstring(state, areKnown(needs<areaNamesNeeds>) ? playerAreaName() : "");
    return 1;
}

/* What is in the middle of the screen, or nil. */
int whatPlayerLooksAt(lua_State *state) {
    constexpr float usual = 30.0F; /* metres */
    constexpr float farthest = 200.0F;
    const float reach = numberOr(state, 1, usual, 1.0F, farthest);
    RayEnd end;
    if (areKnown(needs<cameraRayNeeds>) && cameraRay(reach, end) && end.entity) {
        pushEntity(state, end.entity);
    } else {
        lua_pushnil(state);
    }
    return 1;
}

int setOnDuty(lua_State *state) {
    const bool on = switchAt(state, 1);
    scriptOf(state).changes.isOnDuty = on;
    menu::natives::policeIgnore.call(Player::current(), on);
    return 0;
}

constexpr luaL_Reg playerFunctions[] = {
    {"area", gameFunction<areaOfPlayer>},
    {"looksAt", gameFunction<whatPlayerLooksAt>},
    {"onDuty", gameFunction<setOnDuty>},
    {nullptr, nullptr},
};

/* Into a table that is there already. */
void addTo(lua_State *state, const char *name, const luaL_Reg *functions) {
    lua_getglobal(state, name);
    luaL_setfuncs(state, functions, 0);
    lua_pop(state, 1);
}

} // namespace

void addDuty(lua_State *state) {
    addEntityMethods(state, methods);
    addTo(state, "world", worldFunctions);
    addTo(state, "player", playerFunctions);
}

void updateDuty() {
    updateLit();
    for (const Script &script : all) {
        if (isRunning(script) && script.changes.isOnDuty) {
            menu::natives::crimesIgnore.call(Player::current(), true); /* the game forgets it after each frame */
            return;
        }
    }
}

void endDuty(Script &script) {
    if (script.changes.isOnDuty) {
        script.changes.isOnDuty = false;
        menu::natives::policeIgnore.call(Player::current(), false);
    }
    for (int32_t i = lit.size() - 1; i >= 0; i--) {
        if (lit[i].owner == &script) {
            if (lit[i].car) {
                switchSiren(lit[i], false);
            }
            lit.remove(i);
        }
    }
}

} // namespace scripts
