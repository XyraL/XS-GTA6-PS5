#pragma once

#include <cstdint>
#include <string_view>

#include "ol_loader/game.hpp"

/* The two calls in the game that give a menu its frames, see base/docs/HOOKS.md. */

namespace ol::loader {

enum class CallsOf : uint8_t {
    Game,           /* as it came */
    AnotherProgram, /* or this copy of the game has other code there */
    ThisMenu,       /* it was loaded before, and its loader is gone */
};

/*
 * Whose they are. When they are not the game's, the log gets what is there, to tell which program it was. This menu
 * knows itself by `folder`, the one it has on the console: its core has that as text, and so do others with theirs.
 */
CallsOf whoHasTheCalls(const Game &game, std::string_view folder);

} // namespace ol::loader
