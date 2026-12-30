#pragma once

#include "ol/ol.hpp"

/* Giant and tiny vehicles. Only the picture changes: they drive and hit things as always. */
namespace size {

/* Whether something has another size than normal, or gets its own back. */
bool isOn();

/* The game works out where a vehicle is again and again, so this goes after that and before the picture: at the end of
 * the camera's update, possibly on another thread. */
void apply();

inline constexpr auto needs = ol::listOf<ol::nearbyNeeds, ol::natives::pedVehicle, menu::addresses::gameCamera,
                                         menu::addresses::gameCameraClass, menu::values::gameCameraView>;

} // namespace size

extern const ol::Page sizePage;
extern const ol::Feature sizeFeature;
