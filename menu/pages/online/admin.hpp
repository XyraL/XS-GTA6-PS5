#pragma once

#include "ol/ol.hpp"

/* Looking after a game: for the host, and for the admins that there are. */
namespace lan {

extern const ol::Page adminPage;

/* When a game of this player starts. */
void sendAdminPassword();

/* Call it every frame of a game with others: remembers the password that worked. */
void updateAdmin();

/* What an admin can do to one player, as rows for the page of that player. `playerNow` says who it is. */
extern int32_t managed;
ol::List<const ol::Item> manageItems();
void openManaged(int32_t player);

} // namespace lan

extern const ol::Feature adminFeature;
