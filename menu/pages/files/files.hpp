#pragma once

#include "common/xml.hpp"
#include "ol/ol.hpp"

/* XML files: maps, cars and outfits that people share. */

extern ol::Page xmlPage;
extern const ol::Feature xmlFeature;

/* What the parts in this folder share. */
namespace xmlFiles {

/* --- Maps (map_file.cpp) -------------------------------------------------------------------------- */

namespace maps {

/* Reads a map and starts to put it into the world. Returns false when there is nothing in it to place. */
bool load(ol::List<const char> text, bool beforePlayer);

/* What the player spawned, but not what is a part of something else. Returns how many things that are. */
int32_t save(ol::TextWriter &out);

/* Returns false when there was none. */
bool removeAll();

void frame();
void forget();

/* Such as "12 of 40 placed, 3 not in GTA 6". Empty when there was no map. */
void writeState(ol::TextWriter &out);

inline constexpr auto needs = ol::listOf<ol::propNeeds, ol::Entity::removeNeeds, menu::natives::entityHold,
                                         ol::natives::entityKeep, ol::Player::teleportNeeds>;

} // namespace maps

/* --- Cars and outfits (things.cpp) ------------------------------------------------------------------ */

/* The first one in the text. These return false when there is none that can be used, and say why. */
bool loadCar(ol::List<const char> text);
bool loadOutfit(ol::List<const char> text);

bool saveCar(ol::TextWriter &out);
bool saveOutfit(ol::TextWriter &out);

/* The model that a file means: by its number, or else by its name. 0 when it has neither. */
uint64_t modelOf(const char *number, const char *name);

/* Numbers with spaces or commas in between. */
int32_t readNumbers(const char *text, ol::List<uint32_t> out);

} // namespace xmlFiles
