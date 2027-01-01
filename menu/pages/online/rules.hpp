#pragma once

#include "ol/ol.hpp"

/* What the host and the admins have set for everybody, and what it does in this game. */
namespace lan {

/* Of the game that the player is in. */
uint16_t ruleNow(xl_rule rule);
bool hasHostTime(); /* and not that of the player who came first */
bool isAdmin();     /* or the host */

/* Call it in every frame of a game with others. `streets` is how much traffic the player wants. */
void followRules(const ol::Player &player, int32_t streets);

/* Everything is as the player wants it again. */
void forgetRules();

} // namespace lan
