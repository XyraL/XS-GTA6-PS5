#pragma once

#include "ol/ol.hpp"

/* The clothes of somebody else on the player's own body, such as a uniform. Their face, their hands and their jewellery
 * stay their own. The other one appears out of sight for a moment, to see what they wear. */
namespace borrowed {

/* What can be put on and taken off by itself. */
enum class Part : uint8_t { Hat, Eyes, Mask, Headset, Vest, Gloves };
inline constexpr const char *partNames[] = {"hat", "eyes", "mask", "headset", "vest", "gloves", nullptr};
inline constexpr int32_t parts = ol::count(partNames) - 1;

/* A bit for each part that stays off. Returns false when this version of the game cannot do it. */
bool wear(uint64_t model, uint32_t without);

/* Until all of it is on. */
bool isChanging();

/* Why it did not work the last time, or nullptr. */
const char *problem();

/* Whether these clothes have it, and whether it is on. */
bool has(Part part);
bool isOn(Part part);
void set(Part part, bool on);

/* The player is about to wear something else. */
void forget();

extern const ol::Feature feature;

inline constexpr auto needs =
    ol::listOf<ol::Clothes::needs, ol::personNeeds, ol::natives::entityKeep, ol::natives::entityVisible,
               ol::natives::entityFreeze, ol::Entity::removeNeeds, menu::natives::pedIgnoreEvents>;

} // namespace borrowed
