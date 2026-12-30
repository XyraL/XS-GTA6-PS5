#pragma once

#include "ol/types.hpp"

/* How the game keeps its settings and the tabs for them. */

namespace ol::settingsAbi {

/* What the game wants to know about a setting for its row, such as its title. It asks for each by a number. */
struct AttributeIds {
    uint32_t control;
    uint32_t section;
    uint32_t page;
    uint32_t title;
    uint32_t about;
    uint32_t noDefault; /* only whether it is there */
    uint32_t least;
    uint32_t most;
    uint32_t step;
};

/* Where the game has these numbers, from addresses::settingAttributes. */
inline constexpr uintptr_t controlPlace = 0x00;
inline constexpr uintptr_t sectionPlace = 0x0c;
inline constexpr uintptr_t pagePlace = 0x10;
inline constexpr uintptr_t titlePlace = 0x30;
inline constexpr uintptr_t aboutPlace = 0x34;
inline constexpr uintptr_t noDefaultPlace = 0x3c;

/* The same from addresses::settingRanges. */
inline constexpr uintptr_t leastPlace = 0x00;
inline constexpr uintptr_t mostPlace = 0x10;
inline constexpr uintptr_t stepPlace = 0x20;

enum class ValueType : uint8_t { Toggle = 0, Number = 6 };

/* Two settings that every version has, one of each type. */
inline constexpr uint32_t hdrName = 0xE65683E1;
inline constexpr uint32_t hdrBrightnessName = 0x374DA11D;

/* What a setting is made of. Both parts are longer; this much of them is enough for the game. */
struct GameSetting {
    uintptr_t kind;
    uintptr_t details;
    uint64_t unknown[6];
};

struct Details {
    uintptr_t attributes; /* an object whose second function finds one */
    uint64_t unknown[2];
    uint32_t name;
    ValueType type;
    uint8_t padding[3];
    uint64_t unknown2[4];
};

static_assert(sizeof(GameSetting) == 0x40 && sizeof(Details) == 0x40, "they must match the game");
static_assert(offsetof(Details, name) == 0x18 && offsetof(Details, type) == 0x1c, "they must match the game");

/* What visits every setting to make the rows of a page. */
inline constexpr uintptr_t visitorPage = 0x10;

/* What it visits. */
struct Member {
    uintptr_t setting;
    uint64_t unknown;
    uintptr_t value; /* the game reads and writes it there */
};

/* A tab, which the game allocates and starts. */
struct Tab {
    uintptr_t kind;
    uint64_t unknown;
    uintptr_t innerKind;
    uint64_t zero;
    uint32_t zero2;
    uint8_t zero3;
    uint8_t padding[3];
    uint32_t page;
    uint32_t id;
    uint32_t title;
    uint32_t pane;
    bool isSelected;
    uint8_t padding2[7];
};

static_assert(sizeof(Tab) == 0x40 && offsetof(Tab, page) == 0x28 && offsetof(Tab, isSelected) == 0x38,
              "it must match the game");

/* The place of the function that counts the tabs of a list, in the table of the list. */
inline constexpr uintptr_t countTabs = 0x80;

/* A text of the game, of the kind addresses::textPlain. */
struct Text {
    uintptr_t kind;
    const char *characters;
};

} // namespace ol::settingsAbi
