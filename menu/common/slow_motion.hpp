#pragma once

#include "ol/ol.hpp"

/* Slow motion, shown on more than one page. */
namespace slowMotion {

extern int32_t choice;
extern const char *const names[];

inline constexpr ol::Item item = ol::Choice("Slow motion", choice, names)
                                     .needs(ol::needs<menu::natives::timeScale>)
                                     .about("Slows down the whole game, but not in a game on LINK");

/* Slow motion in this frame only. When there is more than one, the slowest counts. */
void useNow(float scale = 0.5F);

/* The speed of everybody in a game with others, in this frame. Nobody has slow motion of their own then. */
void share(float scale);

/* Call every frame. */
void update();

} // namespace slowMotion
