#pragma once

#include "ol/ol.hpp"

/* LINK: others in the same network, or over a server of somebody's own, play in the same city. */
extern const ol::Page onlinePage;
extern const ol::Feature onlineFeature; /* needs joinFeature and serversFeature too */

#ifdef OL_BESIDE_A_MENU
extern const ol::Page linkSettingsPage;
#endif

/* An animation that the menu starts for the player, or an empty one when it stops them. */
void showAnimationToOthers(uint32_t file, uint32_t clip, bool isLoop);
