#pragma once

#include "ol/ol.hpp"

/* Powers: turn back time, stop it, and walk through portals */
extern const ol::Page powersPage;

/* --- Rewind ------------------------------------------------------------------------------------ */

namespace rewinding {

extern bool isOn;
extern int32_t button;
extern int32_t speed; /* times as fast as it happened */
extern const char *const buttonNames[];
extern const ol::IntRange speedRange;

} // namespace rewinding
extern const ol::Feature rewindFeature;

inline constexpr auto rewindNeeds =
    ol::listOf<ol::Entity::moveNeeds, ol::Entity::velocityNeeds, ol::natives::entitySpin,
               menu::natives::entitySetHeading, ol::natives::entitySetHealth>;

/* --- Stop time --------------------------------------------------------------------------------- */

namespace stopTime {

extern bool isOn;
extern int32_t radius; /* metres */
extern const ol::IntRange radiusRange;

} // namespace stopTime
extern const ol::Feature stopTimeFeature;

inline constexpr auto stopTimeNeeds =
    ol::listOf<ol::nearbyNeeds, ol::Entity::velocityNeeds, menu::natives::entityHold, menu::natives::pedIgnoreEvents,
               ol::natives::pedStopTasks>;

/* --- Portals ----------------------------------------------------------------------------------- */

namespace portals {

extern bool isGunOn;   /* each shot puts one where it lands */
extern bool carsToo;   /* the traffic uses them as well */
extern int32_t colors;
extern const char *const colorNames[];

/* The two take turns. */
void putWhereLooked();
void putHere();
void removeBoth();

} // namespace portals
extern const ol::Feature portalsFeature;
