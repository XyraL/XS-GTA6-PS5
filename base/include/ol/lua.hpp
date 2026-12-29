#pragma once

#include "../../third_party/lua/lua.h"

#include "../../third_party/lua/lauxlib.h"

#include "../../third_party/lua/lualib.h"

#include "ol/types.hpp"

/*
 * Lua for scripts that somebody else wrote. Each program has its own memory, and only the parts of Lua that cannot do
 * any harm: no files, no other programs, no compiled code. What it can do with the game is up to the functions that a
 * menu gives it.
 */

namespace ol {

/* All programs share this much. */
inline constexpr size_t luaMemorySize = 0x300000;

/* A new program with room for so many bytes, or nullptr when there is not enough left. */
lua_State *openLua(size_t mostMemory);
void closeLua(lua_State *state);

/* The bytes that a program uses. */
size_t luaMemoryOf(lua_State *state);

/* How many instructions a program may run at once. This takes some milliseconds, which the player just notices. */
inline constexpr int64_t luaSteps = 400'000;

/*
 * Everything that is done with a program has to happen in here, as any error ends in it:
 *
 *     char error[128];
 *     const bool isDone = runLua(state, [](lua_State *state) {
 *         const auto &text = *static_cast<const Text *>(lua_touserdata(state, 1));
 *         ...
 *         return 0;
 *     }, &text, error);
 *
 * It runs on a stack of its own, as the one of the game may be too small. A program that does more than so many steps
 * is stopped with an error too. Returns false after an error. It cannot be called from inside of another one.
 */
bool runLua(lua_State *state, lua_CFunction work, void *data, List<char> error, int64_t steps = luaSteps);

/* Whether a program runs right now. */
bool isLuaRunning();

/* Functions for scripts that ask the game for something. They run on the game's stack: {"heal", gameFunction<heal>} */
int onGameStack(lua_State *state, lua_CFunction function);
template <lua_CFunction function> int gameFunction(lua_State *state) {
    return onGameStack(state, function);
}

} // namespace ol
