# Lua

`lua.hpp`, `script_files.hpp`

Runs programs in Lua 5.4 that somebody else wrote. The header is not part of `ol/ol.hpp`, so include `ol/lua.hpp`. A
program has memory of its own and cannot reach files, the network or other programs. What it can do with the game is up
to the functions that a menu gives it.

`ScriptFiles` has the texts. They are the `.lua` files in `/data/<id>/scripts/` on the console, a folder that the loader
makes when it is not there.

| | |
|---|---|
| `ScriptFiles::read()`, `isReading()` | reads the folder, which takes a moment |
| `ScriptFiles::haveChanged()` | whether a file was added, changed or removed since then |
| `ScriptFiles::count()`, `name(script)`, `text(script)` | sorted by name, at most 40, without the ending |
| `ScriptFiles::problem(script)` | why a text is empty: more than 128 KB, more than 512 KB together, or not readable |
| `openLua(most)`, `closeLua(state)` | a new program that may use so many bytes; all of them share 3 MB |
| `runLua(state, work, data, error)` | everything that is done with a program has to happen in here |
| `gameFunction<fn>` | a function for scripts that asks the game for something |

Any error in a script ends in `runLua`, which then returns false and has the message. So does a loop without an end:
400,000 steps are the most at once, which takes a few milliseconds.

`runLua` has a stack of its own, because the one of the game may be too small for Lua. The game's functions want the
game's stack, so wrap each function that calls a native in `gameFunction`. It may still raise an error or yield.
