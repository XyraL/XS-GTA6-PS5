#pragma once

#include "ol/ol.hpp"

/* What the host and the admins choose for everybody. */
namespace lan {

extern const ol::Page serverSettingsPage;

extern bool isPvp; /* as the user wants it in a game of their own */

/* When a game of this player starts: everybody gets what they chose before. */
void sendServerSettings();

/* Call it every frame: the page shows what counts now. */
void updateServerSettings();

} // namespace lan

extern const ol::Feature serverSettingsFeature;
