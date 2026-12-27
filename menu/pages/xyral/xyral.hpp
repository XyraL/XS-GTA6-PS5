#pragma once

#include "ol/ol.hpp"

/* What only this menu has. */
extern const ol::Page xyralPage;
extern const ol::Feature performanceFeature;

/* Live theme: the colors of the menu move. */
extern const ol::Feature liveThemeFeature;
extern int32_t liveTheme;
extern const char *const liveThemeNames[];
void stopLiveTheme(); /* the colors stay as they are */

/* Menu looks: layout, colors and fonts in one press. The first one is how the menu starts. */
extern const ol::Page menuLooksPage;
extern const ol::Feature looksFeature;
void resetLookLayout();
void resetLookColors();

/* The name of the menu in a corner of the screen, with the time and the speed. */
extern const ol::Feature tagFeature;
extern bool showsTag;

/* One-tap modes: each switches on several mods. */
extern const ol::Page modesPage;

/* Chaos Roulette: something random happens again and again, after a countdown. */
extern const ol::Page roulettePage;
extern const ol::Feature rouletteFeature;
void spinRoulette();

/* Race & Stunt Maker: tracks of gates and ramps that the player builds, and races on them. */
extern const ol::Page racePage;
extern const ol::Feature raceFeature;

/* One of the fast cars, in front of the player. */
void spawnFastCar();

/* Fireworks around the player for some seconds. Nobody gets hurt. */
void startFireworks(int32_t rockets);
