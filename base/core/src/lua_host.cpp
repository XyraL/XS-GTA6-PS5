#include "ol/lua.hpp"

#include "core/lua_heap.hpp"
#include "core/lua_libc.hpp"
#include "core/lua_steps.hpp"
#include "ol/game.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

constexpr int32_t mostPrograms = 48;
constexpr int stepsBetweenChecks = 1000;
constexpr uint64_t mostTime = 300'000; /* microseconds, for work that takes long without many steps */

struct Program {
    lua_State *state = nullptr;
    size_t used = 0;
    size_t most = 0;
};

struct Run {
    lua_State *state = nullptr;
    lua_CFunction work = nullptr;
    void *data = nullptr;
    List<char> error;
    void *gameStack = nullptr;
    uint16_t gameNumbers = 0;
    int64_t stepsLeft = 0;
    uint64_t start = 0;
    bool isDone = false;
    libc::JumpPlace way = {}; /* out of an error that nothing catches */
};

/* The block that all programs share. */
alignas(16) uint8_t block[luaMemorySize];

LuaHeap &heap() {
    static constinit LuaHeap instance;
    static constinit bool isReady = false;
    if (!isReady) {
        instance.reset(block, sizeof block);
        isReady = true;
    }
    return instance;
}

constinit Program programs[mostPrograms];
constinit Run *current = nullptr;

void *allocate(void *owner, void *part, size_t sizeBefore, size_t size) {
    auto &program = *static_cast<Program *>(owner);
    const size_t before = part ? sizeBefore : 0; /* for a new one this is its type */
    if (size == 0) {
        heap().free(part);
        program.used -= before;
        return nullptr;
    }
    if (size > before && program.used + size - before > program.most) {
        return nullptr;
    }
    void *const result = heap().resize(part, size);
    if (result) {
        program.used = program.used + size - before;
    }
    return result;
}

Program *programOf(lua_State *state) {
    void *owner = nullptr;
    lua_getallocf(state, &owner);
    return static_cast<Program *>(owner);
}

/* --- Steps ------------------------------------------------------------------------------------- */

void checkSteps(lua_State *state, lua_Debug * /*where*/) {
    if (current && clockMicroseconds() - current->start > mostTime) {
        current->stepsLeft = 0;
    }
    countLuaSteps(state, stepsBetweenChecks);
}

/* Puts the line of the script in front of a message. */
void pushPlace(lua_State *state) {
    constexpr int mostLevels = 3;
    lua_Debug where = {};
    for (int level = 0; level < mostLevels && lua_getstack(state, level, &where) != 0; level++) {
        lua_getinfo(state, "Sl", &where);
        if (where.currentline > 0) {
            lua_pushfstring(state, "%s:%d: ", where.short_src, where.currentline);
            return;
        }
    }
    lua_pushliteral(state, "");
}

} // namespace

uint64_t luaSeed() {
    static constinit uint64_t count = 0;
    constexpr uint64_t spread = 0x9e3779b97f4a7c15;
    constexpr int32_t half = 32;
    const uint64_t number = (clockMicroseconds() + ++count) * spread;
    return number ^ (number >> half);
}

void countLuaSteps(lua_State *state, uint64_t steps) {
    if (!current) {
        return;
    }
    current->stepsLeft -= static_cast<int64_t>(steps);
    if (current->stepsLeft >= 0) {
        return;
    }
    /* A script may catch the error, so from now on it gets one for every step. */
    lua_sethook(state, checkSteps, LUA_MASKCOUNT, 1);
    pushPlace(state);
    lua_pushliteral(state, "this ran too long without Wait()");
    lua_concat(state, 2);
    lua_error(state);
}

/* --- Programs ---------------------------------------------------------------------------------- */

namespace {

int countMemory(lua_State *state) {
    constexpr double kilobyte = 1024.0;
    const char *const what = luaL_optstring(state, 1, "count");
    luaL_argcheck(state, sameText(what, "count"), 1, "only \"count\" works here");
    lua_pushnumber(state, static_cast<double>(programOf(state)->used) / kilobyte);
    return 1;
}

int openLibraries(lua_State *state) {
    constexpr luaL_Reg libraries[] = {
        {LUA_GNAME, luaopen_base},        {LUA_COLIBNAME, luaopen_coroutine}, {LUA_TABLIBNAME, luaopen_table},
        {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math},    {LUA_UTF8LIBNAME, luaopen_utf8},
    };
    for (const luaL_Reg &library : libraries) {
        luaL_requiref(state, library.name, library.func, 1);
        lua_pop(state, 1);
    }
    lua_register(state, "collectgarbage", countMemory);
    /* Lua waits until a program has twice of what it needs, and that can be more than it may have. */
    constexpr int nextAt = 130; /* percent of what was left the last time */
    constexpr int speed = 300;
    lua_gc(state, LUA_GCINC, nextAt, speed, 0);
    return 0;
}

/* Throws away what is not used while there is still some room: the stack of a program cannot grow at its limit. */
void keepRoom(lua_State *state) {
    constexpr size_t parts = 8;
    const Program &program = *programOf(state);
    if (program.used > program.most / parts * (parts - 1)) {
        lua_gc(state, LUA_GCCOLLECT);
    }
}

/* An error outside of runLua's protection. This is a mistake in the menu, but the game can go on. */
int leaveRun(lua_State * /*state*/) {
    if (current) {
        libc::olJump(&current->way, 1);
    }
    return 0;
}

void runProtected(void *data, void *gameStack) {
    auto &run = *static_cast<Run *>(data);
    run.gameStack = gameStack;
    if (libc::olSaveJump(&run.way) != 0) {
        log("lua: an error was not caught");
        TextWriter(run.error.begin(), static_cast<size_t>(run.error.size())).append("Lua stopped");
        return;
    }
    keepRoom(run.state);
    const int top = lua_gettop(run.state);
    lua_sethook(run.state, checkSteps, LUA_MASKCOUNT, stepsBetweenChecks);
    lua_checkstack(run.state, LUA_MINSTACK);
    lua_pushcfunction(run.state, run.work);
    lua_pushlightuserdata(run.state, run.data);
    run.isDone = lua_pcall(run.state, 1, 0, 0) == LUA_OK;
    if (!run.isDone) {
        const char *const text = lua_type(run.state, -1) == LUA_TSTRING ? lua_tostring(run.state, -1) : "unknown error";
        copyText(run.error.begin(), static_cast<size_t>(run.error.size()), text, textLength(text));
    }
    lua_settop(run.state, top);
}

#if __has_feature(address_sanitizer)
/* It only knows the usual stack. */
void runOnOwnStack(Run &run) {
    runProtected(&run, nullptr);
}
#else
/* The deepest calls that Lua allows need 282 KB of it. */
constexpr size_t stackSize = 0x80000;
alignas(16) uint8_t stack[stackSize];

void runOnOwnStack(Run &run) {
    libc::olRunOnStack(runProtected, &run, stack + sizeof stack);
}
#endif

} // namespace

bool isLuaRunning() {
    return current != nullptr;
}

bool runLua(lua_State *state, lua_CFunction work, void *data, List<char> error, int64_t steps) {
    if (current || !state) {
        return false;
    }
    Run run;
    run.state = state;
    run.work = work;
    run.data = data;
    run.error = error;
    run.stepsLeft = steps;
    run.start = clockMicroseconds();
    current = &run;
    run.gameNumbers = libc::setNumberMode(libc::wideNumbers);
    runOnOwnStack(run);
    libc::setNumberMode(run.gameNumbers);
    current = nullptr;
    return run.isDone;
}

int onGameStack(lua_State *state, lua_CFunction function) {
    struct Call {
        lua_State *state;
        lua_CFunction function;
        int results;
    } call = {.state = state, .function = function, .results = 0};
    const auto work = [](void *data, void * /*before*/) {
        auto &inner = *static_cast<Call *>(data);
        inner.results = inner.function(inner.state);
    };
    if (!current) {
        return 0;
    }
    /* An error in the function brings the mode back too, as it jumps. */
    libc::setNumberMode(current->gameNumbers);
    if (current->gameStack) {
        libc::olRunOnStack(work, &call, current->gameStack);
    } else {
        work(&call, nullptr);
    }
    libc::setNumberMode(libc::wideNumbers);
    return call.results;
}

lua_State *openLua(size_t mostMemory) {
    for (Program &program : programs) {
        if (program.state) {
            continue;
        }
        program = {.most = mostMemory};
        lua_State *const state = lua_newstate(allocate, &program);
        if (!state) {
            program = {};
            return nullptr;
        }
        program.state = state;
        lua_atpanic(state, leaveRun);
        char error[64];
        if (!runLua(state, openLibraries, nullptr, error)) {
            closeLua(state);
            return nullptr;
        }
        return state;
    }
    return nullptr;
}

void closeLua(lua_State *state) {
    if (state && !current) {
        Program *const program = programOf(state);
        lua_close(state);
        *program = {};
    }
}

size_t luaMemoryOf(lua_State *state) {
    return state ? programOf(state)->used : 0;
}

} // namespace ol
