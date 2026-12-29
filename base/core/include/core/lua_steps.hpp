#pragma once

#include <stdint.h>

struct lua_State;

namespace ol {

/* What Lua asks its host for. */

/* A number that is another one each time the game is started. */
uint64_t luaSeed();

/* Counts work that a script does without running instructions of its own, and stops a script that does too much of it:
 * see runLua() in ol/lua.hpp. */
void countLuaSteps(lua_State *state, uint64_t steps);

} // namespace ol
