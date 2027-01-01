#pragma once

#include "online/puppet.hpp"

/* The other players: who they are, and somebody in this game for each of them. */
namespace lan {

/* What the user chose. */
inline constexpr ol::IntRange shownRange = {.min = 1, .max = 31, .step = 1, .initial = 16};
inline constexpr ol::IntRange storyRange = {.min = 0, .max = 16, .step = 1, .initial = 4};
extern int32_t mostShown;
extern int32_t mostStory; /* who may look like Jason or Lucia at the same time */
extern bool showsNames;
extern bool showsMarks;

/* Call it in every frame of a game with others. */
void updatePlayers(const ol::Player &player);

/* Takes all of them out of the world. */
void stopPlayers();

/* They are gone without having been removed, as after a loading screen. */
void forgetPlayers();

void animatePlayer(int32_t player, const xl_animation &animation);

/* "" for a place without a player. */
const char *nameOfPlayer(int32_t player);
const char *menuOfPlayer(int32_t player);

/* They cannot write to this player any more, until they leave. */
bool isMuted(int32_t player);
void mute(int32_t player, bool on);

/* A color of their own, for their name. */
uint32_t colorOfPlayer(int32_t player);

} // namespace lan
