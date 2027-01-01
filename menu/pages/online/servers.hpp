#pragma once

#include "online/join.hpp"

/* The games that there are: those nearby, and the servers that the user keeps. */
namespace lan {

extern const ol::Page gamesPage;
extern ol::Page serversPage;

/* nullptr when it is not one of them. */
const Place *findServer(const xl_address &address);

/* Adds it, or updates the one with this address. Returns false when there is no room. */
bool keepServer(const Place &place);
/* Only its password for admins, when it is one of them. */
void keepServerAdmin(const Place &place);

} // namespace lan

extern const ol::Feature serversFeature;
