#pragma once

#include "ol/ol.hpp"

/* What players do with each other: a job over the head, handcuffs, a place to meet. The host needs to know nothing
 * about it. */
namespace lan {

extern const ol::Page rolePage;
extern const ol::Page meetingPage;

/* What the user chose. */
extern const char *const jobNames[];
extern int32_t job;

/* What is known about somebody else. */
struct Role {
    uint8_t job = XL_JOB_NONE;
    bool isCuffed = false;
    bool hasHandsUp = false;
};
const Role &roleOf(int32_t player);
/* "" for none. */
const char *nameOfJob(int32_t job);
uint32_t colorOfJob(int32_t job);

/* Returns false for anything else. */
bool takeTogether(const ol::Player &player, const xl_event &event);

/* Somebody is new in the game, or this player is. They get to know what was told before they came. */
void meetNewPlayer(int32_t player);

/* Call it in every frame of a game with others. */
void updateTogether(const ol::Player &player);

/* Without the others, nothing of it stays. */
void forgetTogether();

/* About one player, for their page. With what only the host and the admins can do. */
ol::List<const ol::Item> roleItems();
void openRole(int32_t player);

} // namespace lan
