#pragma once

#include "ol/types.hpp"

namespace ol {

/* The running game, such as "01.003.001" and "PPSA01547". */
const char *gameVersion();
const char *gameTitle();

/* True from the moment the player can play until the next loading screen. */
bool isInPlay();

/* Game frames since the menu was loaded. The game shows about 30 in a second, or up to 60 with "60 FPS". */
uint32_t frameNumber();

/* Counts 30 in a second at any frame rate, for how long something waits or how often it happens. A slower game counts
 * every frame. */
uint32_t tickNumber();

/* True in one frame of every so many ticks. isTick(30) is once a second, isTick(1) at most 30 times. */
bool isTick(uint32_t every);

/* How long the last frame took. */
float frameSeconds();

/* Microseconds since the game started, or 0 without a clock. */
uint64_t clockMicroseconds();

/* In degrees Celsius, or 0 while it is not known. The chip is the CPU and the GPU together. */
int32_t cpuTemperature();
int32_t chipTemperature();

/* Of the console's fan in percent of what it can do, or 0 while it is not known. */
int32_t fanSpeed();

/* Whether there is a newer version of the menu, as far as the loader has found out. The numbers stay the same. */
enum class UpdateState : uint32_t {
    Off,
    Checking,
    Newest,   /* this one is */
    Loading,  /* updateVersion() */
    Ready,    /* updateVersion() is on the console, and is used from the next start on */
    NoAnswer, /* no internet, or nothing to be found */
    Broken,   /* updateVersion() did not start several times */
};
UpdateState updateState();
/* "" while there is none. */
const char *updateVersion();

/* Shows a text in the game's own help box, which understands codes such as ~b~ (blue), ~s~ (normal)
 * and ~n~ (new line). A text that is still on the screen is not added again. Returns false while
 * the game cannot show one. */
bool showHelp(const char *text);

} // namespace ol
