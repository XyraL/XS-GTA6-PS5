#pragma once

#include "ol/ol.hpp"

/* How far the sliders of the picture go. They change nothing where they are at first. */
namespace lookRanges {
inline constexpr ol::IntRange fromMiddle = {.min = -100, .max = 100, .step = 2, .initial = 0};
inline constexpr ol::IntRange fromHalf = {.min = 0, .max = 100, .step = 1, .initial = 50};
inline constexpr ol::IntRange fromZero = {.min = 0, .max = 100, .step = 1, .initial = 0};
inline constexpr ol::IntRange percent = {.min = 0, .max = 200, .step = 5, .initial = 100};
inline constexpr ol::IntRange filter = {.min = 0, .max = 100, .step = 5, .initial = 100};
} // namespace lookRanges

/* All that a film look changes. At first, that is nothing. */
struct FilmLook {
    /* The Effects Menu */
    int32_t exposure = 0;
    int32_t contrast = 0;
    int32_t highlights = 0;
    int32_t temperature = 0;
    int32_t tint = 0;
    int32_t shadows = 50;
    int32_t saturation = 50;
    int32_t gamma = 50;
    int32_t lensFlare = 50;
    int32_t bloom = 50;
    int32_t sharpness = 0;
    int32_t grain = 0;
    int32_t aberration = 0;

    /* Colours */
    int32_t red = 100;
    int32_t green = 100;
    int32_t blue = 100;
    int32_t colour = 100; /* 0 for black and white */

    /* What it takes away */
    bool noVignette = false;
    bool noDarkEdges = false;

    /* One of screenEffectGroups, or 0 */
    uint32_t filter = 0;
    int32_t filterStrength = 100;

    friend constexpr bool operator==(const FilmLook &, const FilmLook &) = default;
};

struct LookNumber {
    const char *key; /* in a file */
    int32_t FilmLook::*number;
    const ol::IntRange *range;
};

/* All of them but the strength of the filter. Those with the same range are together. */
extern const ol::List<const LookNumber> lookNumbers;

/* So many percent of the way from where the slider changes nothing. */
int32_t mixed(int32_t number, const ol::IntRange &range, int32_t percent);
FilmLook mixed(const FilmLook &look, int32_t percent);

namespace picture {

extern FilmLook look;    /* as the sliders are now */
extern int32_t strength; /* how much of that is shown, in percent */
extern bool isComparing; /* the player wants to see the picture without it */

int32_t shownStrength();

} // namespace picture
