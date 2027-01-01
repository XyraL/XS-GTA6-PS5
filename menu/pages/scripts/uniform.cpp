#include "common/car_place.hpp"
#include "misc/misc.hpp"
#include "scripts/script.hpp"
#include "self/borrowed_clothes.hpp"
#include "self/wardrobe.hpp"
#include "weapon/carried.hpp"
#include "weapon/gear.hpp"

/* What scripts need for jobs with a uniform and equipment: clothes on the player's own body, gear that finds its room,
 * and a place for the car. */

using namespace ol;

namespace scripts {

namespace {

/* --- Gear ------------------------------------------------------------------------------------------- */

const Script *gearOwner;

/* A list of names. They come one after the other, until player.isTakingWeapons() is false. */
int takeWeapons(lua_State *state) {
    constexpr int32_t mostWeapons = 16;
    FixedList<Weapon, mostWeapons> wanted;
    luaL_checktype(state, 1, LUA_TTABLE);
    const auto size = static_cast<int32_t>(lua_rawlen(state, 1));
    luaL_argcheck(state, size <= mostWeapons, 1, "at most 16 weapons");
    for (int32_t i = 1; i <= size; i++) {
        lua_rawgeti(state, 1, i);
        wanted.add(checkWeapon(state, -1));
        lua_pop(state, 1);
    }
    gearOwner = &scriptOf(state);
    gear::take(wanted);
    return 0;
}

int isTakingWeapons(lua_State *state) {
    lua_pushboolean(state, gear::isTaking() ? 1 : 0);
    return 1;
}

int hasWeapon(lua_State *state) {
    const Weapon weapon = checkWeapon(state, 1);
    const Player player = Player::current();
    lua_pushboolean(state, player && player.inventory().hasWeapon(weapon) ? 1 : 0);
    return 1;
}

/* The names of all that the player carries, without tools. */
int listWeapons(lua_State *state) {
    lua_newtable(state);
    lua_Integer listed = 0;
    for (const CarriedWeapon &carried : carriedWeapons()) {
        if (const WeaponInfo *const info = infoOf(carried.weapon)) {
            lua_pushstring(state, info->englishName);
            lua_rawseti(state, -2, ++listed);
        }
    }
    return 1;
}

int putWeaponAway(lua_State *state) {
    lua_pushboolean(state, gear::putAway(checkWeapon(state, 1)) ? 1 : 0);
    return 1;
}

int emptyHands(lua_State * /*state*/) {
    gear::emptyHands();
    return 0;
}

/* --- Clothes ---------------------------------------------------------------------------------------- */

constexpr char digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._";
constexpr int32_t digitBits = 6;
constexpr int32_t digitsOfNumber = 6;
constexpr int32_t mostNumbers = 64;

int32_t valueOf(char digit) {
    for (int32_t i = 0; i < count(digits) - 1; i++) {
        if (digits[i] == digit) {
            return i;
        }
    }
    return -1;
}

/* What the player wears as a text, short enough for the storage. */
int clothes(lua_State *state) {
    char text[(mostNumbers * digitsOfNumber) + 1];
    int32_t length = 0;
    const List<const uint32_t> numbers = wornOutfit();
    for (int32_t i = 0; i < numbers.size() && i < mostNumbers && (i == 0 || numbers[i] != 0); i++) {
        for (int32_t place = digitsOfNumber - 1; place >= 0; place--) {
            constexpr uint32_t mask = (1U << static_cast<uint32_t>(digitBits)) - 1;
            text[length++] = digits[(numbers[i] >> static_cast<uint32_t>(place * digitBits)) & mask];
        }
    }
    lua_pushlstring(state, text, static_cast<size_t>(length));
    return 1;
}

/* The same way back. False when it does not fit this character. */
int wearClothes(lua_State *state) {
    size_t length = 0;
    const char *const text = luaL_checklstring(state, 1, &length);
    static uint32_t numbers[mostNumbers];
    const auto size = static_cast<int32_t>(length) / digitsOfNumber;
    bool isGood = size > 1 && size <= mostNumbers && length % digitsOfNumber == 0;
    for (int32_t i = 0; isGood && i < size; i++) {
        numbers[i] = 0;
        for (int32_t place = 0; place < digitsOfNumber; place++) {
            const int32_t value = valueOf(text[(i * digitsOfNumber) + place]);
            isGood = isGood && value >= 0;
            numbers[i] = (numbers[i] << static_cast<uint32_t>(digitBits)) | static_cast<uint32_t>(value);
        }
    }
    if (isGood && Player::current()) {
        borrowed::forget();
        isGood = wearOutfit({numbers, size});
    }
    lua_pushboolean(state, isGood ? 1 : 0);
    return 1;
}

/* The clothes of somebody else: their name, and then the parts to leave off. */
int wearClothesOf(lua_State *state) {
    const uint64_t model = checkPersonModel(state, 1);
    uint32_t without = 0;
    for (int index = 2; index <= lua_gettop(state); index++) {
        without |= 1U << static_cast<uint32_t>(checkName(state, index, borrowed::partNames));
    }
    lua_pushboolean(state, Player::current() && borrowed::wear(model, without) ? 1 : 0);
    return 1;
}

/* Whether clothes are still on their way, and what went wrong the last time. */
int isDressing(lua_State *state) {
    lua_pushboolean(state, borrowed::isChanging() || Clothes::isChanging() ? 1 : 0);
    lua_pushstring(state, borrowed::problem());
    return 2;
}

/* nil when the clothes have no such part, or else whether it is on. With a second value it goes on or off. */
int clothesPart(lua_State *state) {
    const auto part = static_cast<borrowed::Part>(checkName(state, 1, borrowed::partNames));
    if (lua_gettop(state) > 1) {
        borrowed::set(part, lua_toboolean(state, 2) != 0);
    }
    if (borrowed::has(part)) {
        lua_pushboolean(state, borrowed::isOn(part) ? 1 : 0);
    } else {
        lua_pushnil(state);
    }
    return 1;
}

int isWoman(lua_State *state) {
    lua_pushboolean(state, Player::current().clothes().madeFor() == MadeFor::Women ? 1 : 0);
    return 1;
}

/* The camera of the wardrobe, which the right stick turns. */
int showFront(lua_State *state) {
    const bool on = switchAt(state, 1);
    scriptOf(state).changes.isShown = on;
    if (on) {
        wardrobeCam = true;
        chooseView(wardrobeCamItem);
    } else {
        wardrobeCam = false;
    }
    return 0;
}

constexpr luaL_Reg playerFunctions[] = {
    {"takeWeapons", gameFunction<takeWeapons>},
    {"isTakingWeapons", gameFunction<isTakingWeapons>},
    {"hasWeapon", gameFunction<hasWeapon>},
    {"weapons", gameFunction<listWeapons>},
    {"putAway", gameFunction<putWeaponAway>},
    {"emptyHands", gameFunction<emptyHands>},
    {"clothes", gameFunction<clothes>},
    {"wearClothes", gameFunction<wearClothes>},
    {"wearClothesOf", gameFunction<wearClothesOf>},
    {"isDressing", gameFunction<isDressing>},
    {"clothesPart", gameFunction<clothesPart>},
    {"isWoman", gameFunction<isWoman>},
    {"showFront", gameFunction<showFront>},
    {nullptr, nullptr},
};

/* --- The world -------------------------------------------------------------------------------------- */

/* Metres from the player. The place, a heading, and whether a car can drive from there to the road. */
int findCarPlace(lua_State *state) {
    constexpr float usual = 7.0F; /* metres */
    constexpr float nearest = 4.0F;
    constexpr float farthest = 40.0F;
    const CarPlace place = carPlaceAround(Player::current(), numberOr(state, 1, usual, nearest, farthest));
    if (!place) {
        lua_pushnil(state);
        return 1;
    }
    pushVector(state, place.position);
    lua_pushnumber(state, headingOf(place.forward));
    lua_pushboolean(state, place.isByRoad ? 1 : 0);
    return 3;
}

int isClear(lua_State *state) {
    const Vec3 from = checkPlace(state, 1);
    lua_pushboolean(state, isClearBetween(from, checkPlace(state, 2)) ? 1 : 0);
    return 1;
}

constexpr luaL_Reg worldFunctions[] = {
    {"carPlace", gameFunction<findCarPlace>},
    {"isClear", gameFunction<isClear>},
    {nullptr, nullptr},
};

/* --- People ----------------------------------------------------------------------------------------- */

/* They fall over, and are not hurt. */
int knockDown(lua_State *state) {
    constexpr Vec3 below = {.z = 0.5F};
    const Person person = personAt(state, 1);
    const bool can = person && !person.vehicle();
    if (can) {
        knockOverAt(person.position() - below);
    }
    lua_pushboolean(state, can ? 1 : 0);
    return 1;
}

constexpr luaL_Reg methods[] = {
    {"knockDown", gameFunction<knockDown>},
    {nullptr, nullptr},
};

/* Into a table that is there already. */
void addTo(lua_State *state, const char *name, const luaL_Reg *functions) {
    lua_getglobal(state, name);
    luaL_setfuncs(state, functions, 0);
    lua_pop(state, 1);
}

} // namespace

void addUniform(lua_State *state) {
    addEntityMethods(state, methods);
    addTo(state, "player", playerFunctions);
    addTo(state, "world", worldFunctions);
}

void endUniform(Script &script) {
    if (script.changes.isShown) {
        script.changes.isShown = false;
        wardrobeCam = false;
    }
    if (gearOwner == &script) {
        gearOwner = nullptr;
        gear::stop();
    }
}

} // namespace scripts
