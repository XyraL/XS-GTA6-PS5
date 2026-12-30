#pragma once

#include "ol/ol.hpp"

/* Wardrobe Menu: what the player wears, piece by piece. */
extern const ol::Page wardrobePage;
extern const ol::Feature wardrobeFeature;

/* Tells the lock that the next clothes are meant to be there. */
void allowNewOutfit();

/* What the player wears now, for wearing it again after having been somebody else. */
void rememberClothes();
void wearRememberedClothes();

/* What the player wears, as numbers: who it is made for, then the pieces up to the first 0. */
ol::List<const uint32_t> wornOutfit();

/* The same way back. Returns false when it does not fit this character. */
bool wearOutfit(ol::List<const uint32_t> numbers);
