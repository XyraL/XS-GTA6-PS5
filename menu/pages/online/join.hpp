#pragma once

#include "ol/ol.hpp"

/* The way into the game of somebody else, and back into it when the connection breaks. */
namespace lan {

/* A game that can be joined. */
struct Place {
    char address[22] = {}; /* or nothing */
    char name[XL_NAME] = {};
    char password[XL_PASSWORD] = {};
    char admin[XL_PASSWORD] = {}; /* the password for admins, when the user has it */
};

/* Reads "192.168.0.5" or "192.168.0.5:38600". */
bool readAddress(const char *text, xl_address &out);
/* Takes an address or a friend code, and fills in what it says. */
bool readPlace(const char *text, Place &out);
void writeAddress(const xl_address &address, char (&out)[22]);
bool isSame(const xl_address &a, const xl_address &b);

/* What the others see. One is picked when the user has none. */
const char *ownName();
extern char playerName[XL_NAME];

/* False, with a note on the screen, when there is no way to play now. */
bool canStart();

/* Asks for the password first when the game needs one that is not known. */
void join(const Place &place, bool needsPassword = false);
void joinLast();
/* These ask for the address or the code. That game goes to the servers of the user once it let the player in. */
void joinTyped();
void joinWithCode();
void leave();

/* The password for admins that worked in this game, for the next time. */
void keepAdminPassword(const char *password);

/* After the connection broke, until it is there again or the player has had enough. */
bool isComingBack();
/* The place that the player wants into came from a friend code. */
bool isByCode();
void stopComingBack();

/* Tell it what happens: that the player is in a game now, that it is over or did not work, and each frame. */
void arrive(const ol::online::Status &status);
void goOut(const ol::online::Status &status);
void updateJoining(const ol::online::Status &status);
void forgetJoining();

extern bool comesBack; /* what the user chose */

} // namespace lan

extern const ol::Feature joinFeature;
