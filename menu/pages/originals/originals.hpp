#pragma once

#include "ol/ol.hpp"

/* Vexx Originals: mods that only this menu has */
extern const ol::Page originalsPage;

/* --- Help for them --------------------------------------------------------------------------- */

namespace originals {

inline constexpr uint32_t white = 0xFFFFFF;
inline constexpr uint32_t gray = 0xC8D2DC;
inline constexpr uint32_t gold = 0xFFC83C;
inline constexpr uint32_t red = 0xFF4B4B;
inline constexpr uint32_t green = 0x5CE07A;

/* The records are in the settings. */
inline constexpr ol::IntRange recordRange = {.min = 0, .max = 1'000'000'000, .step = 1, .initial = 0};

/* A line at the top of the screen in this frame, below those of the others. Nothing in photo mode. */
void showLine(const char *big, uint32_t color, const char *small = "");

/* 75 as 1:15 */
void writeClock(ol::TextWriter &out, int32_t seconds);

/* 12345 as 12,345 */
void writePoints(ol::TextWriter &out, int32_t points);

/* Cars, trucks and motorcycles, but nothing that flies, floats or runs on rails. */
bool isRoadVehicle(const ol::Vehicle &vehicle);

/* Adds cash when the game takes it, and tells how much. */
void pay(int32_t cash);

} // namespace originals

/* --- Speed Bomb: a bomb in the car that goes off when it gets too slow ----------------------- */

namespace speedBomb {
extern bool isOn;
extern int32_t limit; /* km/h */
extern int32_t fuse;  /* seconds */
extern int32_t best;  /* seconds */
extern const ol::IntRange limitRange;
extern const ol::IntRange fuseRange;
void restart();
} // namespace speedBomb
extern const ol::Feature speedBombFeature;

/* --- Heat Check: how long the player lasts with the police after them ------------------------ */

namespace heatCheck {
extern bool isOn;
extern int32_t stars;
extern int32_t wage; /* index into wageNames */
extern int32_t best; /* seconds */
extern const ol::IntRange starsRange;
extern const char *const wageNames[];
void changed();
} // namespace heatCheck
extern const ol::Feature heatCheckFeature;

/* --- Drift Points ---------------------------------------------------------------------------- */

namespace driftPoints {
extern bool isOn;
extern int32_t best;
void restart();
} // namespace driftPoints
extern const ol::Feature driftPointsFeature;

/* --- Repo Man: steal the marked car and get it away from there ------------------------------- */

namespace repoMan {
extern bool isOn;
extern int32_t wage; /* for the first one */
extern int32_t best; /* cars in a row */
extern const ol::IntRange wageRange;
void restart();
} // namespace repoMan
extern const ol::Feature repoManFeature;
inline constexpr auto repoNeeds = ol::listOf<ol::nearbyNeeds, ol::Player::moneyNeeds>;

/* --- Ride Swap: another car again and again, at full speed ----------------------------------- */

namespace rideSwap {
extern bool isOn;
extern int32_t every; /* seconds */
extern const ol::IntRange everyRange;
void restart();
/* Once. Does nothing when the player drives nothing. */
void swapNow();
} // namespace rideSwap
extern const ol::Feature rideSwapFeature;
inline constexpr auto rideNeeds =
    ol::listOf<ol::vehicleNeeds, ol::Person::enterNeeds, ol::Entity::velocityNeeds, ol::Entity::removeNeeds,
               ol::natives::entitySetPosition, ol::natives::vehicleKeepEngine, ol::natives::vehicleStartEngine>;

/* --- Midas Touch: every car that the player gets into turns to gold -------------------------- */

namespace midas {
extern bool isOn;
extern bool nearToo;
extern int32_t metal; /* index into metalNames */
extern const char *const metalNames[];
void forget();
/* The cars around the player, once. */
void touchNearby();
} // namespace midas
extern const ol::Feature midasFeature;

/* --- Money Rain: bags of cash around the player ---------------------------------------------- */

namespace moneyRain {
extern bool isOn;
extern int32_t amount; /* index into amountNames */
extern const char *const amountNames[];
/* So many bags, one after the other. */
void start(int32_t bags);
} // namespace moneyRain
extern const ol::Feature moneyRainFeature;
