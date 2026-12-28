#include "ol/ol.hpp"

/* The color themes to choose from. The first one is the default. The settings keep the place in the list, so new ones
 * go to the end. */

namespace ol {

namespace {

/* The pictures in menu/assets/headers, in the order of their file names. */
enum Header : int32_t { Gold, Sunset, Sign, Candy, Ice, Black, Red, Violet, Silver, Rose };

} // namespace

const char *const headerNames[] = {
    "Of the theme", "Gold and diamonds", "Chrome sunset",         "Neon sign", "Candy", "Ice", "Blackout",
    "Redline",      "Ultraviolet",       "Silver and diamonds", "Rose gold", nullptr,
};

const char *const accentNames[] = {
    "Iced Out", "Chrome Sunset", "Neon Sign",  "Candy",  "Deep Freeze", "Blackout",  "Redline",  "Ultraviolet",
    "Platinum", "Rose Gold",     "XyraL",      "XyraL Blue", "Coral Bay", "Ocean",   "Crimson",  "Lime",
    "Amber",    "Violet",        "Flamingo",   "Lagoon", "Graphite",    "Midnight",  "Mint",     "Copper",
    "Rose",     "Sand",          "Neon Night", "Toxic",  "Blood Moon",  "Vaporwave", nullptr,
};

// clang-format off
const Accent accents[] = {
    {.left = 0xE8A92A, .right = 0x7A4A08, .background = 0x0D0905, .text = 0xFFF6E2,
     .heading = 0xFFCB57, .value = 0xFFD98A, .icon = 0xFFD98A, .picture = Gold},
    {.left = 0xFF4F9A, .right = 0xFF9A5C, .background = 0x1B0A2E, .text = 0xFFF4EC,
     .heading = 0xFFB27A, .value = 0xFFC49A, .icon = 0xFFD2B0, .picture = Sunset},
    {.left = 0xFF2F92, .right = 0x5A2BFF, .background = 0x080518, .text = 0xF2F6FF,
     .heading = 0x35D8FF, .value = 0x5FE3FF, .icon = 0xFF7ABF, .picture = Sign},
    {.left = 0xFF2F9A, .right = 0x7A3BFF, .background = 0x241036, .text = 0xFFF2FC,
     .heading = 0xFF9ADB, .value = 0xFFB3E4, .icon = 0xFFC4EC, .picture = Candy},
    {.left = 0x2FA8FF, .right = 0x0F3FB0, .background = 0x04101F, .text = 0xEFFAFF,
     .heading = 0x7FD6FF, .value = 0xA9E4FF, .icon = 0xBFEBFF, .picture = Ice},
    {.left = 0x8FE000, .right = 0x2E5A00, .background = 0x070906, .text = 0xF2F7EA,
     .heading = 0xB4FF3C, .value = 0xC8FF6A, .icon = 0xC8FF6A, .picture = Black},
    {.left = 0xFF2A2A, .right = 0x5E0610, .background = 0x0B0506, .text = 0xFFF0EE,
     .heading = 0xFF6A5E, .value = 0xFF8F84, .icon = 0xFF9A90, .picture = Red},
    {.left = 0x9A4DFF, .right = 0x3A12A0, .background = 0x0A0618, .text = 0xF6F0FF,
     .heading = 0xC79AFF, .value = 0xD3B0FF, .icon = 0xD9BCFF, .picture = Violet},
    {.left = 0xC3CCD6, .right = 0x4A525C, .background = 0x0A0B0D, .text = 0xF7FAFC,
     .heading = 0xDDE5EC, .value = 0xE6EDF3, .icon = 0xE9EFF4, .picture = Silver},
    {.left = 0xF08C9C, .right = 0x7E3446, .background = 0x12080B, .text = 0xFFF3F2,
     .heading = 0xFFB3B8, .value = 0xFFC4C6, .icon = 0xFFCBCB, .picture = Rose},
    {.left = 0xFF3D9A, .right = 0x7A2BD6, .background = 0x120722, .text = 0xFFF4FA, .picture = Sunset},
    {.left = 0x19C8FF, .right = 0x5B1FA6, .background = 0x05070F, .picture = Sign},
    {.left = 0xE8705A, .right = 0x3A1A3C, .picture = Sunset},
    {.left = 0x1E5BFF, .right = 0x0A1A5E, .picture = Ice},
    {.left = 0xE8283C, .right = 0x5A0C14, .picture = Red},
    {.left = 0x58C832, .right = 0x16480E, .picture = Black},
    {.left = 0xF5A01E, .right = 0x5E360A, .picture = Gold},
    {.left = 0x8A48F0, .right = 0x2A125C, .picture = Violet},
    {.left = 0xFF5FA2, .right = 0x1FB5B0, .background = 0x140A12, .picture = Candy},
    {.left = 0x19C3C7, .right = 0x0B3A4A, .background = 0x061012, .picture = Ice},
    {.left = 0x9AA3AD, .right = 0x2A2E33, .picture = Silver},
    {.left = 0x4A63D8, .right = 0x0A0D24, .background = 0x05071A, .text = 0xDCE4FF, .picture = Ice},
    {.left = 0x7FE3B0, .right = 0x1C4A3A, .picture = Black},
    {.left = 0xC9743A, .right = 0x3B1B10, .background = 0x120A06, .text = 0xFFEBDC, .picture = Rose},
    {.left = 0xFF8FB0, .right = 0x5A1F3A, .picture = Rose},
    {.left = 0xE3C78A, .right = 0x4A3A20, .text = 0xFFF6E0, .picture = Gold},
    {.left = 0xFF2BD6, .right = 0x1230FF, .background = 0x080312, .picture = Sign},
    {.left = 0xB6FF00, .right = 0x0B5A2A, .background = 0x050B04, .text = 0xF2FFD9, .picture = Black},
    {.left = 0xFF1E1E, .right = 0x1A0000, .background = 0x0A0202, .text = 0xFFE3E0, .picture = Red},
    {.left = 0xFF7AD9, .right = 0x35D6E8, .background = 0x140A22, .picture = Candy},
};
// clang-format on

static_assert(count(accents) == count(accentNames) - 1, "every theme needs a name and its colors");
static_assert(count(headerNames) == Rose + 3, "every header picture needs a name");

} // namespace ol
