#include "scripts/script.hpp"
#include "weapon/weapon.hpp"

/* What scripts can do with the player. player.entity() is somebody like the others, with all of their functions. */

using namespace ol;

namespace scripts {

namespace {

int entity(lua_State *state) {
    pushEntity(state, Player::current());
    return 1;
}

int position(lua_State *state) {
    pushVector(state, Player::current().position());
    return 1;
}

int heading(lua_State *state) {
    lua_pushnumber(state, headingOf(Player::current().forward()));
    return 1;
}

int vehicle(lua_State *state) {
    pushEntity(state, Player::current().vehicle());
    return 1;
}

int isAlive(lua_State *state) {
    const Player player = Player::current();
    lua_pushboolean(state, player && player.isAlive() ? 1 : 0);
    return 1;
}

int health(lua_State *state) {
    lua_pushinteger(state, Player::current().health());
    return 1;
}

int heal(lua_State * /*state*/) {
    if (const Player player = Player::current()) {
        player.heal();
        player.refillArmour();
    }
    return 0;
}

/* The world there is loaded first. */
int teleport(lua_State *state) {
    const Vec3 place = checkPlace(state, 1);
    const Arrival arrival = lua_toboolean(state, 2) != 0 ? Arrival::Exact : Arrival::Ground;
    lua_pushboolean(state, Player::teleport(place, arrival) ? 1 : 0);
    return 1;
}

int isTeleporting(lua_State *state) {
    lua_pushboolean(state, Player::isTeleporting() ? 1 : 0);
    return 1;
}

int wantedLevel(lua_State *state) {
    lua_pushinteger(state, Player::current().wantedLevel());
    return 1;
}

int setWantedLevel(lua_State *state) {
    const int32_t stars = checkInteger(state, 1, 0, Player::mostStars);
    if (const Player player = Player::current()) {
        player.setWantedLevel(stars);
    }
    return 0;
}

int money(lua_State *state) {
    lua_pushinteger(state, Player::current().money());
    return 1;
}

constexpr int32_t mostMoney = 1'000'000; /* at once */

int addMoney(lua_State *state) {
    const int32_t amount = checkInteger(state, 1, 0, mostMoney);
    lua_pushboolean(state, amount > 0 && Player::current().addMoney(amount) ? 1 : 0);
    return 1;
}

int takeMoney(lua_State *state) {
    const int32_t amount = checkInteger(state, 1, 0, mostMoney);
    lua_pushboolean(state, amount > 0 && Player::current().takeMoney(amount) ? 1 : 0);
    return 1;
}

/* The BuckMe account. Scripts that need it can look whether player.bank is there, as older menus do not have it. */
int bank(lua_State *state) {
    lua_pushinteger(state, Player::current().money(Account::Bank));
    return 1;
}

/* False when it is more than the game takes at once, or than fits into the account. */
int addBank(lua_State *state) {
    const int32_t amount = checkInteger(state, 1, 0, mostMoney);
    const Player player = Player::current();
    const bool fits = amount > 0 && amount <= player.mostToAdd(Account::Bank);
    lua_pushboolean(state, fits && player.addMoney(amount, Account::Bank) ? 1 : 0);
    return 1;
}

int takeBank(lua_State *state) {
    const int32_t amount = checkInteger(state, 1, 0, mostMoney);
    lua_pushboolean(state, amount > 0 && Player::current().takeMoney(amount, Account::Bank) ? 1 : 0);
    return 1;
}

int weapon(lua_State *state) {
    const WeaponInfo *const info = infoOf(Player::current().inventory().currentWeapon());
    if (info) {
        lua_pushstring(state, info->englishName);
    } else {
        lua_pushnil(state);
    }
    return 1;
}

int fillWeapon(lua_State *state) {
    const Weapon wanted = checkWeapon(state, 1);
    if (Player::current().inventory().hasWeapon(wanted)) {
        fillAmmo(wanted);
    }
    return 0;
}

constexpr luaL_Reg functions[] = {
    {"entity", gameFunction<entity>},
    {"position", gameFunction<position>},
    {"heading", gameFunction<heading>},
    {"vehicle", gameFunction<vehicle>},
    {"isAlive", gameFunction<isAlive>},
    {"health", gameFunction<health>},
    {"heal", gameFunction<heal>},
    {"teleport", gameFunction<teleport>},
    {"isTeleporting", gameFunction<isTeleporting>},
    {"wanted", gameFunction<wantedLevel>},
    {"setWanted", gameFunction<setWantedLevel>},
    {"money", gameFunction<money>},
    {"addMoney", gameFunction<addMoney>},
    {"takeMoney", gameFunction<takeMoney>},
    {"bank", gameFunction<bank>},
    {"addBank", gameFunction<addBank>},
    {"takeBank", gameFunction<takeBank>},
    {"weapon", gameFunction<weapon>},
    {"fillAmmo", gameFunction<fillWeapon>},
    {nullptr, nullptr},
};

} // namespace

void addPlayer(lua_State *state) {
    addTable(state, "player", functions);
}

} // namespace scripts
