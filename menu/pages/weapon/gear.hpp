#pragma once

#include "ol/ol.hpp"

/* Equipment for a job. The player gets the weapons one after the other, and each one has to arrive. Only what they
 * brought along makes room for it, never what they just got. */
namespace gear {

/* The first ones matter most. */
void take(ol::List<const ol::Weapon> weapons);

bool isTaking();
void stop();

/* One that the player has on them goes into the storage, or away when it is not owned. False when they have none. */
bool putAway(ol::Weapon weapon);

void emptyHands();

extern const ol::Feature feature;

} // namespace gear
