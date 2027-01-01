#include "misc/film_look.hpp"

using namespace ol;

namespace {

constexpr LookNumber numbers[] = {
    {"exposure", &FilmLook::exposure, &lookRanges::fromMiddle},
    {"contrast", &FilmLook::contrast, &lookRanges::fromMiddle},
    {"highlights", &FilmLook::highlights, &lookRanges::fromMiddle},
    {"temperature", &FilmLook::temperature, &lookRanges::fromMiddle},
    {"tint", &FilmLook::tint, &lookRanges::fromMiddle},
    {"shadows", &FilmLook::shadows, &lookRanges::fromHalf},
    {"saturation", &FilmLook::saturation, &lookRanges::fromHalf},
    {"gamma", &FilmLook::gamma, &lookRanges::fromHalf},
    {"lens_flare", &FilmLook::lensFlare, &lookRanges::fromHalf},
    {"bloom", &FilmLook::bloom, &lookRanges::fromHalf},
    {"sharpness", &FilmLook::sharpness, &lookRanges::fromZero},
    {"grain", &FilmLook::grain, &lookRanges::fromZero},
    {"aberration", &FilmLook::aberration, &lookRanges::fromZero},
    {"red", &FilmLook::red, &lookRanges::percent},
    {"green", &FilmLook::green, &lookRanges::percent},
    {"blue", &FilmLook::blue, &lookRanges::percent},
    {"colour", &FilmLook::colour, &lookRanges::percent},
};

/* A look that changes nothing has all sliders where they are at first. */
constexpr bool startsWithNothing() {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const LookNumber &each : numbers) {
        if (FilmLook{}.*each.number != each.range->initial) {
            return false;
        }
    }
    return true;
}
static_assert(startsWithNothing());

} // namespace

const List<const LookNumber> lookNumbers = numbers;

int32_t mixed(int32_t number, const IntRange &range, int32_t percent) {
    constexpr int32_t whole = 100;
    const int32_t part = (number - range.initial) * percent;
    return range.initial + ((part + (part < 0 ? -whole / 2 : whole / 2)) / whole);
}

FilmLook mixed(const FilmLook &look, int32_t percent) {
    FilmLook out;
    if (percent <= 0) {
        return out;
    }
    out = look;
    for (const LookNumber &each : numbers) {
        out.*each.number = mixed(look.*each.number, *each.range, percent);
    }
    if (look.filter != 0) {
        out.filterStrength = mixed(look.filterStrength, lookRanges::fromZero, percent);
    }
    return out;
}

namespace picture {

FilmLook look;
int32_t strength;
bool isComparing;

int32_t shownStrength() {
    return isComparing ? 0 : strength;
}

} // namespace picture
