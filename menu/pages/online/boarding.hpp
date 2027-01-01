#pragma once

#include "ol/ol.hpp"

/* Getting in with somebody. By itself the game goes for the driver's seat, and pulls out the one who sits there. */
namespace lan {

/* Call it in every frame of a game with others, after the vehicles. */
void updateBoarding(const ol::Player &player);

void forgetBoarding();

/* The first seat for a passenger that nobody has or is about to get, or seats::driver for none. */
int32_t freeSeat(const ol::Vehicle &vehicle, uint16_t id);

} // namespace lan
