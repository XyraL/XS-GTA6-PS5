#pragma once

#include "ol/keyboard.hpp"

/* The console's own keyboard. The game stands still while it is open. */

namespace ol {

/* As typeText. */
bool openSystemKeyboard(const char *title, const char *start, void (*done)(const char *text));

bool isSystemKeyboardOpen();

/* Forgets one that is open. */
void resetSystemKeyboard();

/* Call once per game frame. */
void updateSystemKeyboard();

} // namespace ol
