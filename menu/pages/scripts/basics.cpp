#include "scripts/script.hpp"

/* What every script needs: threads, events, vectors, texts, and values that stay when the game is closed. */

using namespace ol;

namespace scripts {

char kept[6000];

namespace {

constexpr char vectorName[] = "vector3";

/* --- Threads and events ---------------------------------------------------------------------------- */

int createThread(lua_State *state) {
    lua_settop(state, 1);
    startThread(state, 0);
    return 0;
}

int64_t checkTime(lua_State *state, int index) {
    constexpr lua_Number longest = 86'400'000; /* a day */
    const lua_Number time = luaL_checknumber(state, index);
    luaL_argcheck(state, time >= 0 && time <= longest, index, "a time in milliseconds is needed");
    return static_cast<int64_t>(time);
}

int setTimeout(lua_State *state) {
    const int64_t time = checkTime(state, 1);
    lua_settop(state, 2);
    startThread(state, 0, time);
    return 0;
}

int wait(lua_State *state) {
    const int64_t time = lua_isnoneornil(state, 1) ? 0 : checkTime(state, 1);
    currentThread(state).wakeAt = now() + time;
    return lua_yield(state, 0);
}

constexpr const char *eventNames[] = {
    "playStarted", "playerDied", "playerRevived", "vehicleEntered", "vehicleLeft", "weaponChanged",
    "wantedChanged", "menuOpened", "menuClosed", "stopped", nullptr,
};

/* Events that the script makes up itself have a colon in their name, so that a mistyped one is noticed. */
int on(lua_State *state) {
    const char *const name = luaL_checkstring(state, 1);
    if (!hasInside(name, ":")) {
        checkName(state, 1, eventNames);
    }
    luaL_checktype(state, 2, LUA_TFUNCTION);
    lua_getfield(state, LUA_REGISTRYINDEX, "handlers");
    if (lua_getfield(state, -1, name) != LUA_TTABLE) {
        lua_pop(state, 1);
        lua_newtable(state);
        lua_pushvalue(state, -1);
        lua_setfield(state, -3, name);
    }
    lua_pushvalue(state, 2);
    lua_rawseti(state, -2, static_cast<lua_Integer>(lua_rawlen(state, -2)) + 1);
    return 0;
}

int emit(lua_State *state) {
    constexpr int mostValues = 8;
    const char *const name = luaL_checkstring(state, 1);
    luaL_argcheck(state, hasInside(name, ":"), 1, "an event of your own needs a name like \"race:won\"");
    const int values = lua_gettop(state) - 1;
    luaL_argcheck(state, values <= mostValues, mostValues + 2, "an event can have 8 values");
    lua_getfield(state, LUA_REGISTRYINDEX, "handlers");
    if (lua_getfield(state, -1, name) != LUA_TTABLE) {
        return 0;
    }
    const int handlers = lua_gettop(state);
    const auto size = static_cast<int>(lua_rawlen(state, handlers));
    for (int i = 1; i <= size; i++) {
        for (int value = 0; value < values; value++) {
            lua_pushvalue(state, 2 + value);
        }
        lua_rawgeti(state, handlers, i);
        startThread(state, values);
    }
    return 0;
}

int clockOfScript(lua_State *state) {
    lua_pushinteger(state, now() - scriptOf(state).startedAt);
    return 1;
}

/* --- Texts ------------------------------------------------------------------------------------------ */

/* The values as one text on the stack, with spaces in between. */
const char *joinValues(lua_State *state) {
    const int values = lua_gettop(state);
    luaL_Buffer out;
    luaL_buffinit(state, &out);
    for (int i = 1; i <= values; i++) {
        if (i > 1) {
            luaL_addchar(&out, ' ');
        }
        luaL_tolstring(state, i, nullptr);
        luaL_addvalue(&out);
    }
    luaL_pushresult(&out);
    return lua_tostring(state, -1);
}

int print(lua_State *state) {
    char line[256];
    TextWriter(line).append("[scripts] ", scriptOf(state).name, ": ", joinValues(state));
    log(line);
    return 0;
}

int notifyInGame(lua_State *state) {
    char text[256];
    TextWriter(text).append(lua_tostring(state, 1));
    lua_pushboolean(state, showHelp(text) ? 1 : 0);
    return 1;
}

int notify(lua_State *state) {
    joinValues(state);
    lua_replace(state, 1);
    lua_settop(state, 1);
    return gameFunction<notifyInGame>(state);
}

/* --- Vectors ---------------------------------------------------------------------------------------- */

int makeVector(lua_State *state) {
    constexpr const char *parts[] = {"x", "y", "z"};
    for (int i = 0; i < count(parts); i++) {
        luaL_checknumber(state, i + 1);
    }
    lua_createtable(state, 0, count(parts));
    for (int i = 0; i < count(parts); i++) {
        lua_pushvalue(state, i + 1);
        lua_setfield(state, -2, parts[i]);
    }
    luaL_setmetatable(state, vectorName);
    return 1;
}

int addVectors(lua_State *state) {
    pushVector(state, checkVector(state, 1) + checkVector(state, 2));
    return 1;
}

int subtractVectors(lua_State *state) {
    pushVector(state, checkVector(state, 1) - checkVector(state, 2));
    return 1;
}

int multiplyVector(lua_State *state) {
    const int number = lua_isnumber(state, 1) != 0 ? 1 : 2;
    pushVector(state, checkVector(state, 3 - number) * static_cast<float>(luaL_checknumber(state, number)));
    return 1;
}

int divideVector(lua_State *state) {
    const auto number = static_cast<float>(luaL_checknumber(state, 2));
    luaL_argcheck(state, number != 0.0F, 2, "a vector cannot be divided by 0");
    pushVector(state, checkVector(state, 1) * (1.0F / number));
    return 1;
}

int negateVector(lua_State *state) {
    pushVector(state, checkVector(state, 1) * -1.0F);
    return 1;
}

int areVectorsEqual(lua_State *state) {
    lua_pushboolean(state, checkVector(state, 1).distanceSquared(checkVector(state, 2)) == 0.0F ? 1 : 0);
    return 1;
}

int lengthOfVector(lua_State *state) {
    lua_pushnumber(state, checkVector(state, 1).length());
    return 1;
}

int writeVector(lua_State *state) {
    const Vec3 vector = checkVector(state, 1);
    lua_pushfstring(state, "vector3(%f, %f, %f)", static_cast<lua_Number>(vector.x), static_cast<lua_Number>(vector.y),
                    static_cast<lua_Number>(vector.z));
    return 1;
}

int distanceOfVector(lua_State *state) {
    lua_pushnumber(state, checkVector(state, 1).distance(checkPlace(state, 2)));
    return 1;
}

int normalOfVector(lua_State *state) {
    pushVector(state, checkVector(state, 1).normalized());
    return 1;
}

int dotOfVectors(lua_State *state) {
    lua_pushnumber(state, checkVector(state, 1).dot(checkVector(state, 2)));
    return 1;
}

constexpr luaL_Reg vectorOperators[] = {
    {"__add", addVectors},  {"__sub", subtractVectors},  {"__mul", multiplyVector}, {"__div", divideVector},
    {"__unm", negateVector}, {"__eq", areVectorsEqual},  {"__len", lengthOfVector}, {"__tostring", writeVector},
    {nullptr, nullptr},
};

constexpr luaL_Reg vectorMethods[] = {
    {"distance", gameFunction<distanceOfVector>},
    {"length", lengthOfVector},
    {"normal", normalOfVector},
    {"dot", dotOfVectors},
    {nullptr, nullptr},
};

/* --- Values that stay ------------------------------------------------------------------------------- */

/*
 * One text in the settings has the values of all scripts, each as "12ab34cd56ef7890sText;". The number stands for the
 * script and the key. The letter behind it is the type, and what could be mistaken for the end is written as %3b.
 */
constexpr int32_t digitsOfKey = 16;
constexpr size_t mostKept = 400; /* letters of a text */

uint64_t keyOf(const Script &script, const char *name) {
    uint64_t hash = 0xcbf29ce484222325;
    const char *const parts[] = {script.name, name};
    for (const char *const part : parts) {
        for (const char *letter = part; *letter != '\0'; letter++) {
            hash = (hash ^ static_cast<uint8_t>(*letter)) * 0x100000001b3;
        }
        hash = (hash ^ 0xffU) * 0x100000001b3; /* no letter has this byte */
    }
    return hash;
}

void writeKey(char (&out)[digitsOfKey + 1], uint64_t key) {
    for (int32_t i = 0; i < digitsOfKey; i++) {
        constexpr uint32_t bitsOfDigit = 4;
        out[i] = "0123456789abcdef"[(key >> (static_cast<uint32_t>(digitsOfKey - 1 - i) * bitsOfDigit)) & 0xfU];
    }
    out[digitsOfKey] = '\0';
}

const char *endOf(const char *value) {
    while (*value != '\0' && *value != ';') {
        value++;
    }
    return value;
}

/* Where a value starts, or nullptr. */
char *findKept(const char (&key)[digitsOfKey + 1]) {
    for (char *entry = kept; *entry != '\0';) {
        const char *const end = endOf(entry);
        if (end - entry > digitsOfKey && sameBytes(entry, key, digitsOfKey)) {
            return entry;
        }
        entry = kept + (end - kept) + (*end == ';' ? 1 : 0);
    }
    return nullptr;
}

void forgetKept(const char (&key)[digitsOfKey + 1]) {
    char *entry = findKept(key);
    if (!entry) {
        return;
    }
    const char *rest = endOf(entry);
    rest += *rest == ';' ? 1 : 0;
    while (*rest != '\0') {
        *entry++ = *rest++;
    }
    *entry = '\0';
}

bool isPlain(char letter) {
    const auto byte = static_cast<uint8_t>(letter);
    return byte > ' ' && letter != ';' && letter != '%' && byte != 0x7fU;
}

/* `out` has room for three times as many letters. */
void hideLetters(TextWriter &out, const char *text, size_t length) {
    constexpr uint32_t bitsOfDigit = 4;
    for (size_t i = 0; i < length; i++) {
        const auto byte = static_cast<uint8_t>(text[i]);
        if (isPlain(text[i])) {
            out.append(text[i]);
        } else {
            out.append('%', "0123456789abcdef"[byte >> bitsOfDigit]);
            out.append("0123456789abcdef"[byte & 0xfU]);
        }
    }
}

int32_t digitOf(char letter) {
    constexpr int32_t letters = 10;
    if (letter >= '0' && letter <= '9') {
        return letter - '0';
    }
    return letter >= 'a' && letter <= 'f' ? letter - 'a' + letters : -1;
}

void pushShown(lua_State *state, const char *text, const char *end) {
    constexpr int32_t sixteen = 16;
    luaL_Buffer out;
    luaL_buffinit(state, &out);
    while (text < end) {
        const bool isHidden = *text == '%' && end - text > 2 && digitOf(text[1]) >= 0 && digitOf(text[2]) >= 0;
        luaL_addchar(&out, isHidden ? static_cast<char>((digitOf(text[1]) * sixteen) + digitOf(text[2])) : *text);
        text += isHidden ? 3 : 1;
    }
    luaL_pushresult(&out);
}

int getKept(lua_State *state) {
    char key[digitsOfKey + 1];
    writeKey(key, keyOf(scriptOf(state), luaL_checkstring(state, 1)));
    lua_settop(state, 2);
    const char *const entry = findKept(key);
    if (!entry) {
        return 1; /* the other value that the script gave */
    }
    const char type = entry[digitsOfKey];
    const char *const value = entry + digitsOfKey + 1;
    pushShown(state, value, endOf(value));
    if (type == 'b') {
        lua_pushboolean(state, sameText(lua_tostring(state, -1), "1") ? 1 : 0);
    } else if (type == 'n' && lua_stringtonumber(state, lua_tostring(state, -1)) == 0) {
        lua_pushvalue(state, 2);
    }
    return 1;
}

int setKept(lua_State *state) {
    static char hidden[(3 * mostKept) + 1];
    char key[digitsOfKey + 1];
    writeKey(key, keyOf(scriptOf(state), luaL_checkstring(state, 1)));
    char type = 's';
    size_t length = 0;
    const char *text = nullptr;
    switch (lua_type(state, 2)) {
    case LUA_TNONE:
    case LUA_TNIL:
        forgetKept(key);
        return 0;
    case LUA_TBOOLEAN:
        type = 'b';
        text = lua_toboolean(state, 2) != 0 ? "1" : "0";
        length = 1;
        break;
    case LUA_TNUMBER:
        type = 'n';
        text = luaL_tolstring(state, 2, &length);
        break;
    case LUA_TSTRING:
        text = lua_tolstring(state, 2, &length);
        luaL_argcheck(state, length <= mostKept, 2, "a text can have 400 letters");
        break;
    default:
        return luaL_argerror(state, 2, "a text, a number, true or false is needed");
    }
    TextWriter value(hidden);
    hideLetters(value, text, length);
    const char *const old = findKept(key);
    const size_t oldLength = old ? static_cast<size_t>(endOf(old) - old) + 1 : 0;
    constexpr size_t others = digitsOfKey + 3; /* the type and both ends */
    if (textLength(kept) - oldLength + value.length() + others > sizeof kept) {
        return luaL_error(state, "there is no more room to keep values");
    }
    forgetKept(key);
    const size_t used = textLength(kept);
    TextWriter(kept + used, sizeof kept - used).append(key, type, hidden, ';');
    return 0;
}

/* --- The script itself ------------------------------------------------------------------------------ */

int stopScript(lua_State *state) {
    scriptOf(state).wantsStop = true;
    if (lua_isyieldable(state) != 0) {
        return lua_yield(state, 0);
    }
    return 0;
}

int nameOfScript(lua_State *state) {
    lua_pushstring(state, scriptOf(state).name);
    return 1;
}

constexpr luaL_Reg basics[] = {
    {"CreateThread", createThread}, {"SetTimeout", setTimeout}, {"Wait", wait},   {"on", on},
    {"AddEventHandler", on},        {"emit", emit},             {"print", print}, {"TriggerEvent", emit},
    {"notify", notify},             {"vector3", makeVector},    {"vec3", makeVector}, {"clock", clockOfScript},
    {"GetGameTimer", clockOfScript}, {nullptr, nullptr},
};

/* The names that FiveM has for them too. */
constexpr luaL_Reg citizen[] = {
    {"CreateThread", createThread}, {"SetTimeout", setTimeout}, {"Wait", wait}, {nullptr, nullptr}};

constexpr luaL_Reg storage[] = {{"get", getKept}, {"set", setKept}, {nullptr, nullptr}};
constexpr luaL_Reg script[] = {{"stop", stopScript}, {"name", nameOfScript}, {nullptr, nullptr}};

} // namespace

void addTable(lua_State *state, const char *name, const luaL_Reg *functions) {
    lua_newtable(state);
    luaL_setfuncs(state, functions, 0);
    lua_setglobal(state, name);
}

void addBasics(lua_State *state) {
    luaL_newmetatable(state, vectorName);
    luaL_setfuncs(state, vectorOperators, 0);
    lua_newtable(state);
    luaL_setfuncs(state, vectorMethods, 0);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);

    lua_pushglobaltable(state);
    luaL_setfuncs(state, basics, 0);
    lua_pop(state, 1);
    addTable(state, "Citizen", citizen);
    addTable(state, "storage", storage);
    addTable(state, "script", script);
}

/* --- Values ----------------------------------------------------------------------------------------- */

void pushVector(lua_State *state, const Vec3 &vector) {
    lua_createtable(state, 0, 3);
    lua_pushnumber(state, vector.x);
    lua_setfield(state, -2, "x");
    lua_pushnumber(state, vector.y);
    lua_setfield(state, -2, "y");
    lua_pushnumber(state, vector.z);
    lua_setfield(state, -2, "z");
    luaL_setmetatable(state, vectorName);
}

Vec3 checkVector(lua_State *state, int index) {
    constexpr const char *parts[] = {"x", "y", "z"};
    if (lua_type(state, index) != LUA_TTABLE) {
        luaL_typeerror(state, index, vectorName);
    }
    float numbers[count(parts)] = {};
    for (int i = 0; i < count(parts); i++) {
        lua_getfield(state, index, parts[i]);
        int isNumber = 0;
        numbers[i] = static_cast<float>(lua_tonumberx(state, -1, &isNumber));
        lua_pop(state, 1);
        if (isNumber == 0) {
            luaL_typeerror(state, index, vectorName);
        }
    }
    return {.x = numbers[0], .y = numbers[1], .z = numbers[2]};
}

Vec3 checkPlace(lua_State *state, int index) {
    if (isEntity(state, index)) {
        return checkEntity(state, index).position();
    }
    constexpr float farthest = 50'000.0F; /* metres; the comparison is also false for what is not a number */
    const Vec3 place = checkVector(state, index);
    const auto isInWorld = [](float part) { return part > -farthest && part < farthest; };
    luaL_argcheck(state, isInWorld(place.x) && isInWorld(place.y) && isInWorld(place.z), index,
                  "this place is not in the world");
    return place;
}

float checkNumber(lua_State *state, int index, float min, float max) {
    const lua_Number number = luaL_checknumber(state, index);
    luaL_argcheck(state, number == number, index, "this is not a number");
    return clamp(static_cast<float>(number), min, max);
}

float numberOr(lua_State *state, int index, float value, float min, float max) {
    return lua_isnoneornil(state, index) ? value : checkNumber(state, index, min, max);
}

int32_t checkInteger(lua_State *state, int index, int32_t min, int32_t max) {
    const lua_Number number = luaL_checknumber(state, index);
    luaL_argcheck(state, number == number, index, "this is not a number");
    return static_cast<int32_t>(clamp(number, static_cast<lua_Number>(min), static_cast<lua_Number>(max)));
}

int32_t integerOr(lua_State *state, int index, int32_t value, int32_t min, int32_t max) {
    return lua_isnoneornil(state, index) ? value : checkInteger(state, index, min, max);
}

uint32_t colorOr(lua_State *state, int index, uint32_t color) {
    constexpr int32_t white = 0xFFFFFF;
    return static_cast<uint32_t>(integerOr(state, index, static_cast<int32_t>(color), 0, white));
}

int32_t checkName(lua_State *state, int index, const char *const *names, const char *otherwise) {
    const char *const name = otherwise ? luaL_optstring(state, index, otherwise) : luaL_checkstring(state, index);
    for (int32_t i = 0; names[i]; i++) {
        if (isSameName(names[i], name)) {
            return i;
        }
    }
    luaL_Buffer known;
    luaL_buffinit(state, &known);
    luaL_addstring(&known, "there is no \"");
    luaL_addstring(&known, name);
    luaL_addstring(&known, "\", only ");
    for (int32_t i = 0; names[i]; i++) {
        luaL_addstring(&known, i > 0 ? ", " : "");
        luaL_addstring(&known, names[i]);
    }
    luaL_pushresult(&known);
    return luaL_argerror(state, index, lua_tostring(state, -1));
}

Vec3 directionOf(float heading) {
    return {.x = -sin(heading * degree), .y = cos(heading * degree)};
}

float headingOf(const Vec3 &direction) {
    return withinTurn(ol::headingOf(direction.x, direction.y)) / degree;
}

namespace {

char small(char letter) {
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
}

bool startsWith(const char *text, const char *part) {
    for (; *part != '\0'; text++, part++) {
        if (small(*text) != small(*part)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool isSameName(const char *a, const char *b) {
    return textLength(a) == textLength(b) && startsWith(a, b);
}

bool hasInside(const char *text, const char *part) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (; *text != '\0'; text++) {
        if (startsWith(text, part)) {
            return true;
        }
    }
    return *part == '\0';
}

} // namespace scripts
