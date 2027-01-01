#pragma once

#include "ol/ol.hpp"

/* What the others get to know about this player, and what they do to this player. */
namespace lan {

/* Call it in every frame of a game with others. */
void tellState(const ol::Player &player);

/* While there is nobody to play, as in a loading screen. */
void tellAway();

/* Somebody has hit this player. */
void takeHit(const ol::Player &player, int32_t percent);

/* An admin wants something from this player: an XL_EVENT_ORDER. */
void followOrder(const ol::Player &player, const xl_event &event);
/* Call it every frame, for an admin who holds them where they are. */
void stayHeld(const ol::Player &player);
void letGo();

/* Two cannot have the same seat: the one who moves the vehicle stays. */
void clearSeat(const ol::Player &player);

/* Into a free seat of the vehicle that somebody else is in, or next to them. */
void rideWith(int32_t player);
void goTo(int32_t player);

/* Time and weather as in the game of the leader. */
void shareWorld(bool isOn);
void keepOwnWorld();

} // namespace lan
