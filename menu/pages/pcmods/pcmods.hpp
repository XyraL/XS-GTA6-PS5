#pragma once

#include "ol/ol.hpp"

/* PC mods: .asi and .dll files that were made for the PC version of the game with ViceHook. The menu comes without any.
 * What works and what does not is in menu/docs/PC_MODS.md. */

extern ol::Page pcModsPage;
extern const ol::Feature pcModsFeature;

namespace pcMods {

bool isAnyOn();

/* Whether buttons of the controller are keys for them, and not for the game. */
bool usesController();

/* For "Disable all mods". */
void stopAll();

/* Switches those on again that stopAll() switched off. Returns false when there were none. */
bool undoStopAll();

} // namespace pcMods
