#pragma once

#include "game.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <map>
#include <vector>

/* What the menu uses to change the picture of the game. */

/* A change of the picture that the menu borrows. */
struct FakeChange {
    static constexpr uint32_t colours = 989;

    struct Number {
        uint32_t id;
        float value;
        float unknown;

        friend bool operator==(const Number &, const Number &) = default;
    };

    struct Change {
        uint32_t capacity;
        uint32_t count;
        Number *numbers;
        uint8_t unknown[0x38];
        uint32_t flags;
        uint32_t unknown2;
    };
    struct Entry {
        uint64_t name;
        const Change *change;
    };

    static constexpr uint32_t name = 0x4d613fa2;
    static constexpr uint32_t switchedOff = 0x4de35220; /* the effect "PartyMode 01" */

    static_assert(offsetof(Change, flags) == 0x48);

    static inline std::vector<Number> numbers;
    static inline Change changes[2];
    static inline Entry entries[2];
    static inline struct {
        const Entry *first;
        uint16_t count;
    } table;
    static inline uint64_t shown;

    static std::vector<Number> own() {
        std::vector<Number> all(7);
        for (Number &number : all) {
            number = {.id = 153 + static_cast<uint32_t>(&number - all.data()), .value = 0.5F, .unknown = 1.0F};
        }
        return all;
    }

    static uint64_t show(uint32_t wanted, bool /*again*/, float /*strength*/) {
        const uint64_t place = wanted == name ? 1U : 2U;
        shown |= place;
        return place;
    }

    static void use() {
        numbers = own();
        changes[0] = {.capacity = 9, .count = 0, .flags = 0x50};
        changes[1] = {.capacity = 9, .count = 7, .numbers = numbers.data()};
        entries[0] = {.name = name, .change = &changes[1]};
        entries[1] = {.name = switchedOff, .change = &changes[0]};
        table = {.first = entries, .count = 2};
        shown = 0;
        ol::test::put(menu::addresses::pictureChanges, &table);
        ol::test::put(menu::addresses::pictureChangeAdd, show);
        ol::test::put(menu::addresses::pictureChangesShown, &shown);
        ol::test::put(menu::values::pictureColors, colours);
    }

    /* -1 when it is not set. */
    static float valueOf(uint32_t id) {
        const auto number = std::ranges::find(numbers, id, &Number::id);
        return number == numbers.end() ? -1.0F : number->value;
    }
};

/* The effects of the photo editor, as the game shows them. */
struct FakeEditor {
    static constexpr uint32_t exposure = 0x21503bc7;
    static constexpr uint32_t contrast = 0x71e83fea;
    static constexpr uint32_t shadows = 0xd5765b94;
    static constexpr uint32_t grain = 0xd1f4b132;

    static inline std::map<uint32_t, std::array<float, 2>> on;

    static void use() {
        on.clear();
        ol::test::put(menu::natives::pictureEffectOn, isOn);
        ol::test::put(menu::natives::pictureEffectStart, start);
        ol::test::put(menu::natives::pictureEffectStop, stop);
        ol::test::put(menu::natives::pictureEffectStrength, setStrength);
        ol::test::put(menu::natives::pictureEffectSide, setSide);
    }

    /* From -1 to 1, and 0 is as in the game. */
    static float shown(uint32_t name) {
        const auto effect = on.find(name);
        return effect == on.end() ? 0.0F : effect->second[1] - effect->second[0];
    }

  private:
    static uint32_t nameOf(const ol::NativeContext *context) { return static_cast<uint32_t>(context->args[0].u); }

    static void isOn(ol::NativeContext *context) { context->result[0].u = on.contains(nameOf(context)) ? 1 : 0; }
    static void start(ol::NativeContext *context) { on[nameOf(context)] = {}; }
    static void stop(ol::NativeContext *context) { on.erase(nameOf(context)); }
    static void setStrength(ol::NativeContext *context) { set(context, 1, context->args[1].f); }
    static void setSide(ol::NativeContext *context) { set(context, context->args[1].i, context->args[2].f); }

    /* Does nothing for one that was not started. */
    static void set(const ol::NativeContext *context, int64_t side, float strength) {
        if (const auto effect = on.find(nameOf(context)); effect != on.end()) {
            effect->second.at(static_cast<size_t>(side)) = strength;
        }
    }
};
