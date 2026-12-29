# Lua 5.4.9

From <https://www.lua.org/ftp/lua-5.4.9.tar.gz>, without the programs `lua` and `luac` and without the libraries `io`,
`os`, `debug` and `package`. A script in the menu may use the game, but no files and no other programs.

Changes, all of them marked or plain cuts:

- The `#include` lines of the C library are gone, as there is none in the game. `core/lua_libc.hpp` has what Lua needs.
- `lauxlib` has nothing about files and no `luaL_newstate`. Scripts get no `dofile`, `loadfile`, `string.dump`, `print`,
  `warn` and `collectgarbage`; the menu brings its own `print` and `collectgarbage("count")`.
- `load` takes text only, and `setmetatable` refuses `__gc`.
- `luai_countstep` or `luai_countsteps` is called in the loops that no hook of Lua sees, so that a script cannot stop the game with them.
- `luaconf.h` has smaller limits: `LUAI_MAXSTACK` and `LUAL_BUFFERSIZE`.

## Licence

Copyright (C) 1994-2026 Lua.org, PUC-Rio.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
