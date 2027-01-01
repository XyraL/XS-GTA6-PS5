#include "common/entity_name.hpp"
#include "common/fight.hpp"
#include "common/people.hpp"
#include "scripts/script.hpp"
#include "vehicle/devices.hpp"
#include "vehicle/plate.hpp"
#include "vehicle/tuning.hpp"

/* What scripts can do with people, vehicles and objects: car:repair() and so on. What is not there any more ignores
 * all of it. */

using namespace ol;

namespace scripts {

namespace {

constexpr char entityName[] = "entity";

bool isPlayer(const Entity &entity) {
    return entity == static_cast<const Entity &>(Player::current());
}

/* --- All of them ------------------------------------------------------------------------------------ */

int exists(lua_State *state) {
    lua_pushboolean(state, checkEntity(state, 1) ? 1 : 0);
    return 1;
}

int kind(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    switch (entity.kind()) {
    case EntityKind::Vehicle:
        lua_pushliteral(state, "vehicle");
        break;
    case EntityKind::Person:
        lua_pushstring(state, entity.asPerson().isAnimal() ? "animal" : "person");
        break;
    case EntityKind::Object:
        lua_pushliteral(state, "object");
        break;
    default:
        lua_pushnil(state);
        break;
    }
    return 1;
}

int name(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    char text[64] = {};
    if (entity) {
        TextWriter out(text);
        writeEntityName(out, entity);
    }
    lua_pushstring(state, text);
    return 1;
}

int position(lua_State *state) {
    pushVector(state, checkEntity(state, 1).position());
    return 1;
}

int setPosition(lua_State *state) {
    checkEntity(state, 1).setPosition(checkPlace(state, 2));
    return 0;
}

int heading(lua_State *state) {
    lua_pushnumber(state, headingOf(checkEntity(state, 1).forward()));
    return 1;
}

int setHeading(lua_State *state) {
    constexpr float most = 720.0F;
    const Entity entity = checkEntity(state, 1);
    const float angle = checkNumber(state, 2, -most, most);
    if (entity) {
        menu::natives::entitySetHeading.call(entity, withinTurn(angle * degree) / degree);
    }
    return 0;
}

int forward(lua_State *state) {
    pushVector(state, checkEntity(state, 1).forward());
    return 1;
}

/* A place seen from there: so many metres to the right, ahead and up. */
int offset(lua_State *state) {
    constexpr float farthest = 10'000.0F;
    const Entity entity = checkEntity(state, 1);
    const float right = checkNumber(state, 2, -farthest, farthest);
    const float ahead = numberOr(state, 3, 0.0F, -farthest, farthest);
    const float up = numberOr(state, 4, 0.0F, -farthest, farthest);
    const Vec3 above = {.z = up};
    pushVector(state, entity.position() + (entity.right() * right) + (entity.forward() * ahead) + above);
    return 1;
}

int distance(lua_State *state) {
    lua_pushnumber(state, checkEntity(state, 1).distanceTo(checkPlace(state, 2)));
    return 1;
}

int velocity(lua_State *state) {
    pushVector(state, checkEntity(state, 1).velocity());
    return 1;
}

/* Faster than this the game loses track of things. */
Vec3 checkVelocity(lua_State *state, int index) {
    constexpr float fastest = 300.0F; /* metres per second */
    const Vec3 wanted = checkVector(state, index);
    const float speed = wanted.length();
    luaL_argcheck(state, speed == speed, index, "this is not a speed");
    return speed > fastest ? wanted.normalized() * fastest : wanted;
}

int setVelocity(lua_State *state) {
    checkEntity(state, 1).setVelocity(checkVelocity(state, 2));
    return 0;
}

int push(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    entity.setVelocity(entity.velocity() + checkVelocity(state, 2));
    return 0;
}

int speed(lua_State *state) {
    lua_pushnumber(state, checkEntity(state, 1).speed());
    return 1;
}

int health(lua_State *state) {
    lua_pushinteger(state, checkEntity(state, 1).health());
    return 1;
}

int freeze(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    const bool on = switchAt(state, 2);
    entity.setFrozen(on);
    if (isPlayer(entity)) {
        scriptOf(state).changes.isFrozen = on;
    }
    return 0;
}

int setInvincible(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    const bool on = switchAt(state, 2);
    entity.setInvincible(on);
    if (isPlayer(entity)) {
        scriptOf(state).changes.isInvincible = on;
    }
    return 0;
}

int setVisible(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    const bool on = switchAt(state, 2);
    entity.setVisible(on);
    if (isPlayer(entity)) {
        scriptOf(state).changes.isHidden = !on;
    }
    return 0;
}

int burn(lua_State *state) {
    if (const Entity entity = checkEntity(state, 1)) {
        menu::natives::entityBurn.call(entity, 1.0F, 0, 0);
    }
    return 0;
}

int remove(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    scriptOf(state).entities.forget(entity);
    lua_pushboolean(state, entity.remove() ? 1 : 0);
    return 1;
}

/* It stays when the script ends. */
int keep(lua_State *state) {
    scriptOf(state).entities.forget(checkEntity(state, 1));
    return 0;
}

/* --- People ----------------------------------------------------------------------------------------- */

int isAlive(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    lua_pushboolean(state, entity && entity.health() > 0 ? 1 : 0);
    return 1;
}

int setHealth(lua_State *state) {
    const Person person = personAt(state, 1);
    constexpr int32_t mostHealth = 100'000;
    person.setHealth(checkInteger(state, 2, 0, mostHealth));
    return 0;
}

int heal(lua_State *state) {
    personAt(state, 1).heal();
    return 0;
}

int kill(lua_State *state) {
    if (const Entity entity = checkEntity(state, 1)) {
        killEntity(entity);
    }
    return 0;
}

int revive(lua_State *state) {
    const Person person = personAt(state, 1);
    if (person && !person.isAlive()) {
        person.revive();
    }
    return 0;
}

int vehicleOf(lua_State *state) {
    pushEntity(state, personAt(state, 1).vehicle());
    return 1;
}

constexpr const char *paceNames[] = {"walk", "run", "sprint", nullptr};

int walkTo(lua_State *state) {
    const Person person = personAt(state, 1);
    const Vec3 place = checkPlace(state, 2);
    const auto pace = static_cast<Pace>(checkName(state, 3, paceNames, "walk") + 1);
    if (person) {
        person.walkTo(place, pace);
    }
    return 0;
}

int wander(lua_State *state) {
    if (const Person person = personAt(state, 1)) {
        walkAround(person);
    }
    return 0;
}

int attack(lua_State *state) {
    const Person person = personAt(state, 1);
    const Person target = lua_isnoneornil(state, 2) ? Player::current() : personAt(state, 2);
    if (person && target && !isPlayer(person)) {
        if (isPlayer(target)) {
            setGroup(person, PersonGroup::HatesPlayer);
        }
        makeBrave(person);
        person.attack(target);
    }
    return 0;
}

/* From the player when nobody is given. */
int flee(lua_State *state) {
    const Person person = personAt(state, 1);
    const Person from = lua_isnoneornil(state, 2) ? Player::current() : personAt(state, 2);
    if (person && from) {
        menu::natives::pedFlee.call(person, from, 0, 0);
    }
    return 0;
}

int cower(lua_State *state) {
    const Person person = personAt(state, 1);
    constexpr float longest = 3600.0F; /* seconds */
    constexpr float usual = 10.0F;
    constexpr float milliseconds = 1000.0F;
    const float time = numberOr(state, 2, usual, 0.0F, longest);
    if (person) {
        menu::natives::pedCower.call(person, static_cast<int32_t>(time * milliseconds), Player::current(), 0);
    }
    return 0;
}

int follow(lua_State *state) {
    const Person person = personAt(state, 1);
    if (person && !isPlayer(person)) {
        setGroup(person, PersonGroup::Player);
        person.followPlayer();
    }
    return 0;
}

int stopFollowing(lua_State *state) {
    const Person person = personAt(state, 1);
    if (person && !isPlayer(person)) {
        person.stopFollowing();
    }
    return 0;
}

int stopTasks(lua_State *state) {
    if (const Person person = personAt(state, 1)) {
        person.stop();
    }
    return 0;
}

/* So that they do not run away from a shot or a fight. */
int ignoreEvents(lua_State *state) {
    const Person person = personAt(state, 1);
    const bool on = switchAt(state, 2);
    if (person) {
        menu::natives::pedIgnoreEvents.call(person, on);
    }
    return 0;
}

/* Into their hands. What is thrown comes in a handful. */
int giveWeapon(lua_State *state) {
    constexpr int32_t mostAtOnce = 25;
    constexpr int32_t handful = 5;
    const Person person = personAt(state, 1);
    const Weapon weapon = checkWeapon(state, 2);
    const int32_t amount = integerOr(state, 3, handful, 1, mostAtOnce);
    const WeaponInfo *const info = infoOf(weapon);
    const bool isThrown = info && info->kind == WeaponKind::Thrown;
    lua_pushboolean(state, person && person.inventory().giveWeapon(weapon, isThrown ? amount : 0) ? 1 : 0);
    return 1;
}

/* Puts them in at once. The driver has seat 0, and the others follow. */
int enter(lua_State *state) {
    const Person person = personAt(state, 1);
    const Vehicle vehicle = vehicleAt(state, 2);
    constexpr int32_t mostSeats = 30;
    const int32_t seat = integerOr(state, 3, 0, 0, mostSeats) + seats::driver;
    const bool isFree = person && vehicle && seat < vehicle.seatCount() + seats::driver && vehicle.isSeatFree(seat);
    if (isFree) {
        person.enter(vehicle, seat);
    }
    lua_pushboolean(state, isFree ? 1 : 0);
    return 1;
}

int leave(lua_State *state) {
    const Person person = personAt(state, 1);
    if (person && person.vehicle()) {
        menu::natives::pedLeaveVehicle.call(person, 0, 0);
    }
    return 0;
}

constexpr int32_t careful = 0x104083;  /* stops at lights and for others */
constexpr int32_t reckless = 0x10003c; /* around everybody, as somebody who flees */
constexpr float usualSpeed = 20.0F;    /* metres per second */
constexpr float fastestDrive = 80.0F;

Vehicle drivenBy(const Person &person) {
    const bool drives = person && menu::natives::pedSeat.call<int32_t>(person) == seats::driver;
    return drives ? person.vehicle() : Vehicle();
}

int driveTo(lua_State *state) {
    constexpr float stopDistance = 6.0F; /* metres */
    const Person person = personAt(state, 1);
    const Vec3 place = checkPlace(state, 2);
    const float fast = numberOr(state, 3, usualSpeed, 1.0F, fastestDrive);
    const int32_t style = lua_toboolean(state, 4) != 0 ? reckless : careful;
    if (const Vehicle vehicle = drivenBy(person)) {
        menu::natives::pedDriveTo.call(person, vehicle, place, fast, style, 1, stopDistance, stopDistance, 0, 0);
    }
    return 0;
}

int driveAround(lua_State *state) {
    const Person person = personAt(state, 1);
    const float fast = numberOr(state, 2, usualSpeed, 1.0F, fastestDrive);
    const int32_t style = lua_toboolean(state, 3) != 0 ? reckless : careful;
    if (const Vehicle vehicle = drivenBy(person)) {
        menu::natives::pedDriveAround.call(person, vehicle, fast, style, 0);
    }
    return 0;
}

/* --- Vehicles --------------------------------------------------------------------------------------- */

int repair(lua_State *state) {
    if (const Vehicle vehicle = vehicleAt(state, 1)) {
        vehicle.repair();
    }
    return 0;
}

int explode(lua_State *state) {
    if (const Vehicle vehicle = vehicleAt(state, 1)) {
        vehicle.explode();
    }
    return 0;
}

int seatCount(lua_State *state) {
    lua_pushinteger(state, vehicleAt(state, 1).seatCount());
    return 1;
}

int isSeatFree(lua_State *state) {
    constexpr int32_t mostSeats = 30;
    const Vehicle vehicle = vehicleAt(state, 1);
    const int32_t seat = integerOr(state, 2, 0, 0, mostSeats) + seats::driver;
    lua_pushboolean(state, vehicle && seat < vehicle.seatCount() + seats::driver && vehicle.isSeatFree(seat) ? 1 : 0);
    return 1;
}

int setEngine(lua_State *state) {
    const Vehicle vehicle = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (vehicle && on) {
        vehicle.startEngine();
    } else if (vehicle) {
        vehicle.letEngineStop();
    }
    return 0;
}

int setLock(lua_State *state) {
    const Vehicle vehicle = vehicleAt(state, 1);
    const bool on = switchAt(state, 2);
    if (vehicle) {
        devices::lock(vehicle, on);
    }
    return 0;
}

int setDoors(lua_State *state) {
    const Vehicle vehicle = vehicleAt(state, 1);
    const bool open = switchAt(state, 2);
    if (vehicle && open) {
        devices::openDoors(vehicle);
    } else if (vehicle) {
        devices::shutDoors(vehicle);
    }
    return 0;
}

int honk(lua_State *state) {
    constexpr float longest = 60.0F; /* seconds */
    constexpr float milliseconds = 1000.0F;
    const Vehicle vehicle = vehicleAt(state, 1);
    const float time = numberOr(state, 2, 1.0F, 0.0F, longest);
    if (vehicle) {
        menu::natives::vehicleHonk.call(vehicle, static_cast<int32_t>(time * milliseconds));
    }
    return 0;
}

int setPlate(lua_State *state) {
    const Vehicle vehicle = vehicleAt(state, 1);
    const char *const text = luaL_checkstring(state, 2);
    lua_pushboolean(state, vehicle && plate::write(vehicle, text) ? 1 : 0);
    return 1;
}

int paint(lua_State *state) {
    if (const Vehicle vehicle = vehicleAt(state, 1)) {
        paintRandomly(vehicle);
    }
    return 0;
}

int wash(lua_State *state) {
    if (const Vehicle vehicle = vehicleAt(state, 1)) {
        vehicle.wash();
    }
    return 0;
}

int upgrade(lua_State *state) {
    if (const Vehicle vehicle = vehicleAt(state, 1)) {
        maxOut(vehicle);
    }
    return 0;
}

int putOnGround(lua_State *state) {
    if (const Vehicle vehicle = vehicleAt(state, 1)) {
        vehicle.putOnGround();
    }
    return 0;
}

/* --- Values ----------------------------------------------------------------------------------------- */

int isSame(lua_State *state) {
    const bool areBoth = isEntity(state, 1) && isEntity(state, 2);
    lua_pushboolean(state, areBoth && checkEntity(state, 1) == checkEntity(state, 2) ? 1 : 0);
    return 1;
}

int write(lua_State *state) {
    const Entity entity = checkEntity(state, 1);
    char text[64];
    TextWriter out(text);
    if (entity) {
        writeEntityName(out, entity);
    } else {
        out.append("gone");
    }
    lua_pushstring(state, text);
    return 1;
}

constexpr luaL_Reg methods[] = {
    {"exists", gameFunction<exists>},
    {"kind", gameFunction<kind>},
    {"name", gameFunction<name>},
    {"position", gameFunction<position>},
    {"setPosition", gameFunction<setPosition>},
    {"heading", gameFunction<heading>},
    {"setHeading", gameFunction<setHeading>},
    {"forward", gameFunction<forward>},
    {"offset", gameFunction<offset>},
    {"distance", gameFunction<distance>},
    {"velocity", gameFunction<velocity>},
    {"setVelocity", gameFunction<setVelocity>},
    {"push", gameFunction<push>},
    {"speed", gameFunction<speed>},
    {"health", gameFunction<health>},
    {"isAlive", gameFunction<isAlive>},
    {"freeze", gameFunction<freeze>},
    {"invincible", gameFunction<setInvincible>},
    {"visible", gameFunction<setVisible>},
    {"burn", gameFunction<burn>},
    {"kill", gameFunction<kill>},
    {"remove", gameFunction<remove>},
    {"keep", gameFunction<keep>},

    {"setHealth", gameFunction<setHealth>},
    {"heal", gameFunction<heal>},
    {"revive", gameFunction<revive>},
    {"vehicle", gameFunction<vehicleOf>},
    {"walkTo", gameFunction<walkTo>},
    {"wander", gameFunction<wander>},
    {"attack", gameFunction<attack>},
    {"flee", gameFunction<flee>},
    {"cower", gameFunction<cower>},
    {"follow", gameFunction<follow>},
    {"stopFollowing", gameFunction<stopFollowing>},
    {"stop", gameFunction<stopTasks>},
    {"ignoreEvents", gameFunction<ignoreEvents>},
    {"giveWeapon", gameFunction<giveWeapon>},
    {"enter", gameFunction<enter>},
    {"leave", gameFunction<leave>},
    {"driveTo", gameFunction<driveTo>},
    {"driveAround", gameFunction<driveAround>},

    {"repair", gameFunction<repair>},
    {"explode", gameFunction<explode>},
    {"seats", gameFunction<seatCount>},
    {"isSeatFree", gameFunction<isSeatFree>},
    {"engine", gameFunction<setEngine>},
    {"lock", gameFunction<setLock>},
    {"doors", gameFunction<setDoors>},
    {"honk", gameFunction<honk>},
    {"plate", gameFunction<setPlate>},
    {"paint", gameFunction<paint>},
    {"wash", gameFunction<wash>},
    {"upgrade", gameFunction<upgrade>},
    {"putOnGround", gameFunction<putOnGround>},
    {nullptr, nullptr},
};

constexpr luaL_Reg operators[] = {
    {"__eq", isSame},
    {"__tostring", gameFunction<write>},
    {nullptr, nullptr},
};

} // namespace

Person personAt(lua_State *state, int index) {
    const Entity entity = checkEntity(state, index);
    luaL_argcheck(state, !entity || entity.kind() == EntityKind::Person, index, "this only works for people");
    return entity.asPerson();
}

Vehicle vehicleAt(lua_State *state, int index) {
    const Entity entity = checkEntity(state, index);
    luaL_argcheck(state, !entity || entity.kind() == EntityKind::Vehicle, index, "this only works for vehicles");
    return entity.asVehicle();
}

bool switchAt(lua_State *state, int index) {
    return lua_isnoneornil(state, index) || lua_toboolean(state, index) != 0;
}

void addEntityMethods(lua_State *state, const luaL_Reg *functions) {
    luaL_getmetatable(state, entityName);
    lua_getfield(state, -1, "__index");
    luaL_setfuncs(state, functions, 0);
    lua_pop(state, 2);
}

void addEntities(lua_State *state) {
    luaL_newmetatable(state, entityName);
    luaL_setfuncs(state, operators, 0);
    lua_newtable(state);
    luaL_setfuncs(state, methods, 0);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);
}

void pushEntity(lua_State *state, const Entity &entity) {
    if (!entity) {
        lua_pushnil(state);
        return;
    }
    *static_cast<Handle *>(lua_newuserdatauv(state, sizeof(Handle), 0)) = entity.handle();
    luaL_setmetatable(state, entityName);
}

Entity checkEntity(lua_State *state, int index) {
    return Entity(*static_cast<const Handle *>(luaL_checkudata(state, index, entityName)));
}

bool isEntity(lua_State *state, int index) {
    return luaL_testudata(state, index, entityName) != nullptr;
}

} // namespace scripts
