#include "common/game_lists.hpp"
#include "common/map_mark.hpp"
#include "common/open_place.hpp"
#include "common/people.hpp"
#include "common/roads.hpp"
#include "scripts/script.hpp"
#include "spooner/objects.hpp"
#include "teleport/teleport.hpp"

/* What scripts can do with the world: its time and weather, what is in it, and marks on the map. */

using namespace ol;

namespace scripts {

namespace {

/* --- Names ------------------------------------------------------------------------------------------ */

/* The one that is called exactly like this, or else the first that has it in its name. -1 for none. */
template <typename Info>
int32_t findName(List<const Info> list, const char *(*nameOfOne)(const Info &), const char *name) {
    int32_t partly = -1;
    for (int32_t i = 0; i < list.size(); i++) {
        const char *const other = nameOfOne(list[i]);
        if (isSameName(other, name)) {
            return i;
        }
        if (partly < 0 && hasInside(other, name)) {
            partly = i;
        }
    }
    return partly;
}

const char *nameOfEntry(const CatalogEntry &entry) {
    return entry.name;
}

/* A name from the lists of the menu, or else what the makers of the game called the model. */
uint64_t findModel(List<const CatalogGroup> groups, const char *name) {
    uint64_t partly = 0;
    for (const CatalogGroup &group : groups) {
        const int32_t found = findName<CatalogEntry>(group.entries, nameOfEntry, name);
        if (found >= 0 && isSameName(group.entries[found].name, name)) {
            return group.entries[found].id;
        }
        partly = partly == 0 && found >= 0 ? group.entries[found].id : partly;
    }
    return partly != 0 ? partly : hashOf(name);
}

const char *checkText(lua_State *state, int index) {
    const char *const text = luaL_checkstring(state, index);
    luaL_argcheck(state, *text != '\0', index, "a name is needed");
    return text;
}

VehicleModel findVehicle(const char *name) {
    const List<const VehicleInfo> vehicles = allVehicles();
    const int32_t found =
        findName<VehicleInfo>(vehicles, [](const VehicleInfo &info) { return info.englishName; }, name);
    return found >= 0 ? vehicles[found].model : static_cast<VehicleModel>(hashOf(name));
}

void addToList(lua_State *state, const char *text) {
    lua_pushstring(state, text);
    lua_rawseti(state, -2, static_cast<lua_Integer>(lua_rawlen(state, -2)) + 1);
}

int listVehicles(lua_State *state) {
    const char *const wanted = luaL_optstring(state, 1, "");
    lua_newtable(state);
    for (const VehicleInfo &info : allVehicles()) {
        if (*wanted == '\0' || isSameName(nameOf(info.kind), wanted)) {
            addToList(state, info.englishName);
        }
    }
    return 1;
}

int listVehicleKinds(lua_State *state) {
    lua_newtable(state);
    for (int32_t i = 0; i < vehicleKinds; i++) {
        addToList(state, nameOf(static_cast<VehicleKind>(i)));
    }
    return 1;
}

int listWeapons(lua_State *state) {
    const char *const wanted = luaL_optstring(state, 1, "");
    lua_newtable(state);
    for (const WeaponInfo &info : allWeapons()) {
        if (*wanted == '\0' || isSameName(nameOf(info.kind), wanted)) {
            addToList(state, info.englishName);
        }
    }
    return 1;
}

int listWeaponKinds(lua_State *state) {
    lua_newtable(state);
    for (int32_t i = 0; i < weaponKinds; i++) {
        addToList(state, nameOf(static_cast<WeaponKind>(i)));
    }
    return 1;
}

int listGroups(lua_State *state, List<const CatalogGroup> groups) {
    lua_newtable(state);
    for (const CatalogGroup &group : groups) {
        addToList(state, group.name);
    }
    return 1;
}

/* All names of a list would need too much of the script's memory. */
int listGroup(lua_State *state, List<const CatalogGroup> groups) {
    const char *const wanted = checkText(state, 1);
    for (const CatalogGroup &group : groups) {
        if (isSameName(group.name, wanted)) {
            lua_newtable(state);
            for (const CatalogEntry &entry : group.entries) {
                addToList(state, entry.name);
            }
            return 1;
        }
    }
    return luaL_error(state, "there is no group \"%s\"", wanted);
}

int listPeopleGroups(lua_State *state) {
    return listGroups(state, peopleGroups);
}

int listPeople(lua_State *state) {
    return listGroup(state, peopleGroups);
}

int listObjectGroups(lua_State *state) {
    return listGroups(state, objectGroups);
}

int listObjects(lua_State *state) {
    return listGroup(state, objectGroups);
}

constexpr luaL_Reg names[] = {
    {"vehicles", listVehicles}, {"vehicleKinds", listVehicleKinds},
    {"weapons", listWeapons},   {"weaponKinds", listWeaponKinds},
    {"people", listPeople},     {"peopleGroups", listPeopleGroups},
    {"objects", listObjects},   {"objectGroups", listObjectGroups},
    {nullptr, nullptr},
};

/* --- New things ------------------------------------------------------------------------------------- */

/* The game makes one of each kind at a time, so scripts wait in a line. */
struct Order {
    Script *script = nullptr;
    uint32_t run = 0;
    uint32_t thread = 0;
    EntityKind kind = EntityKind::None;
    uint64_t model = 0;
    VehicleVariant look;
    Vec3 position;
    Vec3 forward;
    int64_t since = 0;
};

constexpr int64_t patience = 20'000;     /* milliseconds, for the game to make it */
constexpr int64_t mostPatience = 60'000; /* with the time in the line */

FixedList<Order, 32> orders;
Order making;
int64_t madeSince;
bool isMaking;

/* One that nobody waits for any more is taken out of the world again. */
void deliver(EntityKind kind, const Entity &made) {
    if (!isMaking || kind != making.kind) {
        if (made) {
            made.remove();
        }
        return;
    }
    isMaking = false;
    if (finishWaiting(*making.script, making.run, making.thread, made)) {
        if (made) {
            making.script->entities.add(made);
        }
    } else if (made) {
        made.remove();
    }
}

bool request(const Order &order) {
    switch (order.kind) {
    case EntityKind::Vehicle:
        return requestVehicle(
            {.model = static_cast<VehicleModel>(order.model),
             .position = order.position,
             .forward = order.forward,
             .look = order.look},
            [](const Vehicle &vehicle, VehicleResult /*result*/) { deliver(EntityKind::Vehicle, vehicle); });
    case EntityKind::Person:
        return requestPerson({.model = order.model, .position = order.position, .forward = order.forward},
                             [](const Person &person) { deliver(EntityKind::Person, person); });
    default:
        return requestProp({.model = order.model, .position = order.position, .forward = order.forward},
                           [](const Entity &prop) { deliver(EntityKind::Object, prop); });
    }
}

void updateOrders() {
    if (isMaking && now() - madeSince > patience) {
        deliver(making.kind, {});
    }
    if (isMaking || orders.isEmpty()) {
        return;
    }
    const Order next = orders[0];
    if (now() - next.since > mostPatience) {
        orders.remove(0);
        finishWaiting(*next.script, next.run, next.thread, {});
        return;
    }
    making = next;
    madeSince = now();
    isMaking = true; /* it may be ready at once */
    if (request(next)) {
        orders.remove(0);
    } else {
        isMaking = false;
    }
}

int order(lua_State *state, EntityKind kind, uint64_t model, const VehicleVariant &look = {}) {
    Order next;
    next.look = look;
    next.position = checkPlace(state, 2);
    constexpr float most = 720.0F;
    next.forward = directionOf(numberOr(state, 3, 0.0F, -most, most));
    next.kind = kind;
    next.model = model;
    constexpr float above = 1.0F; /* metres */
    constexpr float near = 5.0F;
    float ground = 0.0F;
    if (kind != EntityKind::Vehicle && lua_toboolean(state, 4) == 0 &&
        surfaceBelow(next.position + Vec3{.z = above}, ground) && next.position.z - ground < near) {
        next.position.z = ground + (kind == EntityKind::Person ? above : 0.0F);
    }
    const Thread &thread = currentThread(state);
    next.script = &scriptOf(state);
    next.run = next.script->run;
    next.thread = thread.number;
    next.since = now();
    if (!orders.add(next)) {
        return luaL_error(state, "too many things are being made at once");
    }
    return waitForMade(state);
}

/* What the makers of the game called one: "variant" or "variant/detail", or "=model" for one that is a model by itself.
 */
VehicleVariant lookAt(lua_State *state, int index) {
    const char *const text = luaL_optstring(state, index, "");
    if (*text == '\0') {
        return {};
    }
    if (*text == '=') {
        return {.variant = textKeyOf(text + 1), .detail = VehicleVariant::whole};
    }
    char variant[96] = {};
    int32_t length = 0;
    while (text[length] != '\0' && text[length] != '/' && length < count(variant) - 1) {
        variant[length] = text[length];
        length++;
    }
    return {.variant = textKeyOf(variant), .detail = text[length] == '/' ? textKeyOf(text + length + 1) : 0};
}

int spawnVehicle(lua_State *state) {
    return order(state, EntityKind::Vehicle, static_cast<uint64_t>(findVehicle(checkText(state, 1))), lookAt(state, 4));
}

int spawnPerson(lua_State *state) {
    return order(state, EntityKind::Person, checkPersonModel(state, 1));
}

int spawnObject(lua_State *state) {
    return order(state, EntityKind::Object, findModel(objectGroups, checkText(state, 1)));
}

/* --- What is there ---------------------------------------------------------------------------------- */

constexpr int32_t mostFound = 64;
constexpr float farthestLook = 300.0F; /* metres */
FixedList<Entity, mostFound> found;

int pushFound(lua_State *state) {
    lua_createtable(state, found.size(), 0);
    int32_t listed = 0;
    for (const Entity &entity : found) {
        if (entity) {
            pushEntity(state, entity);
            lua_rawseti(state, -2, ++listed);
        }
    }
    return 1;
}

int findPeople(lua_State *state) {
    constexpr float usual = 50.0F;
    found.clear();
    eachNear(EntityKind::Person, numberOr(state, 1, usual, 0.0F, farthestLook), [](const Entity &entity) {
        if (entity.asPerson().isOut()) {
            found.add(entity);
        }
    });
    return pushFound(state);
}

int findVehicles(lua_State *state) {
    constexpr float usual = 50.0F;
    found.clear();
    eachNear(EntityKind::Vehicle, numberOr(state, 1, usual, 0.0F, farthestLook),
             [](const Entity &entity) { found.add(entity); });
    return pushFound(state);
}

/* There can be thousands of them, so only those close by. */
int findObjects(lua_State *state) {
    constexpr float usual = 10.0F;
    constexpr float farthest = 30.0F;
    constexpr int32_t mostObjects = 32;
    static uintptr_t objects[mostObjects];
    static int32_t size;
    size = 0;
    eachObjectNear(EntityKind::Object, numberOr(state, 1, usual, 0.0F, farthest), [](uintptr_t object) {
        if (size < mostObjects && !isRemoved(object)) {
            objects[size++] = object;
        }
    });
    found.clear();
    for (int32_t i = 0; i < size; i++) {
        found.add(Entity::of(objects[i]));
    }
    return pushFound(state);
}

int findGround(lua_State *state) {
    constexpr float above = 1.0F; /* metres */
    Vec3 place = checkPlace(state, 1);
    float height = 0.0F;
    if (!surfaceBelow(place + Vec3{.z = above}, height)) {
        lua_pushnil(state);
        return 1;
    }
    place.z = height;
    pushVector(state, place);
    return 1;
}

/* Around the player, with nothing in between. */
int findOpenPlace(lua_State *state) {
    constexpr float usualNear = 5.0F;
    constexpr float usualFar = 15.0F;
    const float nearest = numberOr(state, 1, usualNear, 1.0F, farthestLook);
    const float farthest = numberOr(state, 2, nearest > usualFar ? nearest : usualFar, nearest, farthestLook);
    pushVector(state, openPlaceAround(Player::current(), nearest, farthest));
    return 1;
}

int findRoadPlace(lua_State *state) {
    constexpr float usualNear = 50.0F;
    constexpr float usualFar = 200.0F;
    const float nearest = numberOr(state, 1, usualNear, 0.0F, farthestLook);
    const float farthest = numberOr(state, 2, nearest > usualFar ? nearest : usualFar, nearest, farthestLook);
    const RoadPlace place = findRoad(Player::current().position(), nearest, farthest);
    if (!place) {
        lua_pushnil(state);
        return 1;
    }
    pushVector(state, place.position);
    lua_pushnumber(state, headingOf(place.forward));
    return 2;
}

int waypoint(lua_State *state) {
    Vec3 place;
    if (findWaypoint(place)) {
        pushVector(state, place);
    } else {
        lua_pushnil(state);
    }
    return 1;
}

/* --- Time, weather and explosions ------------------------------------------------------------------- */

int time(lua_State *state) {
    const TimeOfDay time = World::time();
    lua_pushinteger(state, time.hour);
    lua_pushinteger(state, time.minute);
    return 2;
}

int setTime(lua_State *state) {
    constexpr int32_t lastHour = 23;
    constexpr int32_t lastMinute = 59;
    World::setTime({.hour = checkInteger(state, 1, 0, lastHour), .minute = integerOr(state, 2, 0, 0, lastMinute)});
    return 0;
}

constexpr const char *weatherNames[] = {
    "sunny",  "clear", "clouds",  "overcast",     "overcastdark", "misty",     "fog",   "drizzle",
    "shower", "rain",  "thunder", "thunderstorm", "hurricane",    "sandstorm", nullptr,
};

/* The names are those of the game, so they are the weathers by their hash. */
int setWeather(lua_State *state) {
    const char *const name = weatherNames[checkName(state, 1, weatherNames)];
    World::setWeather(static_cast<Weather>(textKeyOf(name)));
    return 0;
}

int resetWeather(lua_State * /*state*/) {
    World::resetWeather();
    return 0;
}

constexpr const char *explosionKindNames[] = {
    "grenade", "molotov", "plane", "firework", "lightning", "rocket", nullptr,
};

constexpr ExplosionKind explosionKinds[] = {
    ExplosionKind::Grenade,  ExplosionKind::Molotov,   ExplosionKind::Plane,
    ExplosionKind::Firework, ExplosionKind::Lightning, ExplosionKind::Rocket,
};

int explode(lua_State *state) {
    constexpr float mostDamage = 10.0F;
    const Vec3 place = checkPlace(state, 1);
    const ExplosionKind kind = explosionKinds[checkName(state, 2, explosionKindNames, "grenade")];
    explodeByNobodyAt(place, kind, numberOr(state, 3, 1.0F, 0.0F, mostDamage));
    return 0;
}

/* --- Marks on the map ------------------------------------------------------------------------------- */

constexpr char markName[] = "mark";
constexpr int32_t mostMarks = 48;

struct Mark {
    Script *owner = nullptr;
    uint32_t number = 0;
    Vec3 place;
    Entity entity; /* which it stays on, or none */
    bool followsEntity = false;
    MapMark onMap;
};

struct MarkId {
    int32_t index;
    uint32_t number;
};

Mark marks[mostMarks];
uint32_t lastMark;

void freeMark(Mark &mark) {
    mark.onMap.hide();
    mark.owner = nullptr;
    mark.number = 0;
}

void placeMark(lua_State *state, Mark &mark, int index) {
    mark.place = checkPlace(state, index);
    mark.followsEntity = isEntity(state, index);
    mark.entity = mark.followsEntity ? checkEntity(state, index) : Entity();
}

int addMark(lua_State *state) {
    checkPlace(state, 1);
    for (Mark &mark : marks) {
        if (mark.owner) {
            continue;
        }
        auto &id = *static_cast<MarkId *>(lua_newuserdatauv(state, sizeof(MarkId), 0));
        luaL_setmetatable(state, markName);
        placeMark(state, mark, 1);
        mark.owner = &scriptOf(state);
        mark.number = ++lastMark;
        id = {.index = static_cast<int32_t>(&mark - marks), .number = mark.number};
        return 1;
    }
    return luaL_error(state, "all scripts together can have %d marks", int{mostMarks});
}

/* nullptr for one that is gone. */
Mark *markOf(lua_State *state) {
    const auto &id = *static_cast<const MarkId *>(luaL_checkudata(state, 1, markName));
    Mark &mark = marks[id.index];
    return mark.owner == &scriptOf(state) && mark.number == id.number ? &mark : nullptr;
}

int moveMark(lua_State *state) {
    if (Mark *const mark = markOf(state)) {
        placeMark(state, *mark, 2);
    }
    return 0;
}

int removeMark(lua_State *state) {
    if (Mark *const mark = markOf(state)) {
        freeMark(*mark);
    }
    return 0;
}

constexpr luaL_Reg markMethods[] = {
    {"move", gameFunction<moveMark>},
    {"remove", gameFunction<removeMark>},
    {nullptr, nullptr},
};

/* The game may lose a mark, so they are shown again all the time. */
void updateMarks() {
    for (Mark &mark : marks) {
        if (mark.owner && mark.followsEntity && !mark.entity) {
            freeMark(mark);
        } else if (mark.owner) {
            mark.onMap.show(mark.followsEntity ? mark.entity.position() : mark.place);
        }
    }
}

constexpr luaL_Reg world[] = {
    {"spawnVehicle", gameFunction<spawnVehicle>},
    {"spawnPerson", gameFunction<spawnPerson>},
    {"spawnObject", gameFunction<spawnObject>},
    {"people", gameFunction<findPeople>},
    {"vehicles", gameFunction<findVehicles>},
    {"objects", gameFunction<findObjects>},
    {"ground", gameFunction<findGround>},
    {"openPlace", gameFunction<findOpenPlace>},
    {"road", gameFunction<findRoadPlace>},
    {"waypoint", gameFunction<waypoint>},
    {"time", gameFunction<time>},
    {"setTime", gameFunction<setTime>},
    {"setWeather", gameFunction<setWeather>},
    {"resetWeather", gameFunction<resetWeather>},
    {"explode", gameFunction<explode>},
    {"mark", gameFunction<addMark>},
    {nullptr, nullptr},
};

} // namespace

Weapon checkWeapon(lua_State *state, int index) {
    const char *const name = checkText(state, index);
    const List<const WeaponInfo> weapons = allWeapons();
    const int32_t place = findName<WeaponInfo>(weapons, [](const WeaponInfo &info) { return info.englishName; }, name);
    if (place < 0) {
        luaL_error(state, "there is no weapon \"%s\"", name);
    }
    return weapons[place].weapon;
}

uint64_t checkPersonModel(lua_State *state, int index) {
    return findModel(peopleGroups, checkText(state, index));
}

void addWorld(lua_State *state) {
    luaL_newmetatable(state, markName);
    lua_newtable(state);
    luaL_setfuncs(state, markMethods, 0);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);
    addTable(state, "world", world);
    addTable(state, "names", names);
}

void updateWorld() {
    updateOrders();
    updateMarks();
}

void resetWorld() {
    isMaking = false;
}

void clearWorld(Script &script) {
    for (Mark &mark : marks) {
        if (mark.owner == &script) {
            freeMark(mark);
        }
    }
    for (int32_t i = orders.size() - 1; i >= 0; i--) {
        if (orders[i].script == &script) {
            orders.remove(i);
        }
    }
    script.entities.removeAll();
}

} // namespace scripts
