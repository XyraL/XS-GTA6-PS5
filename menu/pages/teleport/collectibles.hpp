#pragma once

#include "ol/ol.hpp"

/* Collectibles: how many are found, the way to the nearest one that is missing, and marking them as found */
extern const ol::Page collectiblesPage;
extern const ol::Feature collectiblesFeature;

/* Where a find is. Several can belong to one record, such as a pair in two places. */
struct CollectibleSpot {
    uint32_t record; /* its number in the game */
    float x;
    float y;
    float z; /* below -9000 when nobody knows it */
};

struct CollectibleKind {
    const char *name = "";
    ol::List<const CollectibleSpot> spots;
    ol::List<const uint32_t> others; /* records whose place is not known */
};

extern const ol::List<const CollectibleKind> collectibleKinds;

/* What the game remembers about them. */
namespace finds {

/* Whether the game has a record with this number, and whether it is found. */
bool exists(uint32_t record);
bool isFound(uint32_t record);

enum class Mark : uint8_t {
    Done,
    Already, /* it was found before, or the game has no such record */
    Refused, /* it is not what the menu expects */
};

/* Has the game mark it as found. It cannot be undone. */
Mark mark(uint32_t record);

} // namespace finds

inline constexpr auto findNeeds = ol::listOf<menu::addresses::discoverables>;
inline constexpr auto findMarkNeeds =
    ol::listOf<findNeeds, menu::addresses::findMark, menu::addresses::findMarkCounted>;
