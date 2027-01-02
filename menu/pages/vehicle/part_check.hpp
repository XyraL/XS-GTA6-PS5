#pragma once

#include "ol/ol.hpp"

/* Changes the parts of a vehicle, and looks for the next seconds whether they are really there. The game may leave a
 * part out when many change at once. It is put on again then, and a car never stays without its wheels or doors when it
 * had them before. All natives of Vehicle::partNeeds are needed. */
namespace part_check {

void fit(const ol::Vehicle &vehicle, const ol::VehiclePart &part);
void takeOff(const ol::Vehicle &vehicle, ol::PartSlot slot);

/* Makes it wear exactly these, such as the ones of a saved car. */
void wear(const ol::Vehicle &vehicle, ol::List<const ol::VehiclePart> parts);

/* One of the game's ready-made looks. What it does not have comes off when `comesOff` says so for its slot, but a
 * vehicle keeps its own wheels and body parts, and what an earlier look put on does not stay. */
void wearLook(const ol::Vehicle &vehicle, ol::List<const ol::VehiclePart> look, bool (*comesOff)(ol::PartSlot slot));

} // namespace part_check

extern const ol::Feature partCheckFeature;
