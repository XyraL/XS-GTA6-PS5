#pragma once

#include "ol/ol.hpp"

/* The part of the Chaos page about the people nearby. */
namespace pedChaos {

extern int32_t choice;
extern const char *const names[];

/* A purge in this frame, whatever the choice is. Every second one is against the player, or nobody is. */
void purgeNow(bool againstPlayer);

/* Gives everybody nearby a gun. */
void armNearby();

} // namespace pedChaos

extern const ol::Feature pedChaosFeature;
