#pragma once

#include "ol/native.hpp"

/* A keyboard on the screen, for a text that the player types while the game goes on. */

namespace ol {

/* In letters, of which each may take 3 bytes. */
inline constexpr int32_t longestTyped = 40;

/* Opens the keyboard with a title, and with a text to start from. `done` gets what the player typed when they confirm
 * it, and is not called when they cancel. The keyboard has the whole controller until then. Returns false when it
 * cannot open now. */
bool typeText(const char *title, const char *start, void (*done)(const char *text));

/* Whether the keyboard is open. */
bool isTyping();

/* For the keyboard of the console, which `config.systemKeyboard` chooses. The game stands still behind it. */
inline constexpr auto systemKeyboardNeeds =
    listOf<addresses::keyboardOpen, addresses::keyboardState, addresses::keyboardBusy, addresses::keyboardText,
           addresses::systemScreen>;

} // namespace ol
