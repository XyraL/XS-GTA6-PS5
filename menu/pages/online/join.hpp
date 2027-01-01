#pragma once

#include "ol/ol.hpp"

/* The way into the game of somebody else, and back into it when the connection breaks. */
namespace lan {

/* A game that can be joined. */
struct Place {
    char address[22] = {}; /* or nothing */
    char name[XL_NAME] = {};
    char password[XL_PASSWORD] = {};
};

/* Reads "192.168.0.5" or "192.168.0.5:38600". */
bool readAddress(const char *text, xl_address &out);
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
/* Asks for the address. That game goes to the servers of the user once it let the player in. */
void joinTyped();
void leave();

/* After the connection broke, until it is there again or the player has had enough. */
bool isComingBack();
void stopComingBack();

/* Tell it what happens: that the player is in a game now, that it is over or did not work, and each frame. */
void arrive(const ol::online::Status &status);
void goOut(const ol::online::Status &status);
void updateJoining(const ol::online::Status &status);
void forgetJoining();

extern bool comesBack; /* what the user chose */

} // namespace lan

extern const ol::Feature joinFeature;
