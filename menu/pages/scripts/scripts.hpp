#pragma once

#include "ol/ol.hpp"

/* Vexx Scripts: small programs in Lua that the player puts on the console. The menu comes without any. What they can do
 * is in menu/docs/SCRIPTS.md. */

extern ol::Page scriptsPage;
extern const ol::Feature scriptsFeature;

namespace scripts {

/* Whether the player has switched on at least one. */
bool isAnyOn();

/* For "Disable all mods". */
void stopAll();

/* Switches those on again that stopAll() switched off. Returns false when there were none. */
bool undoStopAll();

} // namespace scripts
