#pragma once

#include "core/mod_room.hpp"
#include "core/settings_places.hpp"
#include "core/shared.hpp"
#include "ol/input.hpp"
#include "ol/native.hpp"
#include "ol/types.hpp"

/*
 * What the loader hands to the core, and the functions its hooks call. The loader fills the table
 * for the running game, so the core never depends on a game version or on where the game is mapped.
 */

namespace ol {

/* Stands for an entry the running game version does not have. */
inline constexpr uint64_t unknownOffset = UINT64_MAX;

/* The data starts with 256 RGB colours, and then has the number of its colour for each pixel. */
struct Picture {
    static constexpr uint64_t colors = 256;

    const uint8_t *data;
    int32_t width;
    int32_t height;

    /* In bytes. */
    [[nodiscard]] constexpr size_t size() const {
        return (colors * 3) + (static_cast<size_t>(width) * static_cast<size_t>(height));
    }
};

struct Host {
    static constexpr int32_t mostHeaders = 12;

    uint64_t offsets[offsetCount]; /* live addresses and plain values, by OffsetId::index */
    uint64_t imageBase;

    uint64_t (*clock)(); /* microseconds; may be nullptr */

    /* The part of the memory around an address and what may be done with it. Returns 0 when there is one. May be
     * nullptr. */
    int32_t (*memoryRights)(const void *address, void **start, void **end, uint32_t *rights);

    Picture headers[mostHeaders]; /* the ones after headerCount are empty */
    int32_t headerCount;
    Picture footer;

    const char *gameVersion;
    const char *gameTitle;

    const char *settings; /* the saved text, or nullptr */
    size_t settingsLength;

    SettingsPlaces settingsPlaces; /* of the game's own settings */
    ModRoom mods;                  /* for those that were made for the PC */

    SharedBlock *shared;
};

/* The table given to startCore, or nullptr before it. */
const Host *host();

void startCore(const Host *host);

/* Forgets the last help text. */
void resetHelp();

/* The loader finds these by name. */
extern "C" {

/* From the per-frame hook. Does its work once per game frame. */
void ol_core_tick();

/* What the game gets to see of the controller. The trampoline writes the sticks over those that it read. */
struct PadAnswer {
    uint32_t hidden; /* buttons */
    uint8_t leftX;   /* centered at 128 */
    uint8_t leftY;
    uint8_t rightX;
    uint8_t rightY;
    uint16_t triggers; /* what stays of how far L2 and R2 are pressed: a byte with all bits, or 0 */
};
static_assert(sizeof(PadAnswer) <= 2 * sizeof(uint64_t), "it must fit into two registers");

/* From the controller hook, possibly on another thread. Sticks are signed and centered at 0. */
PadAnswer ol_core_pad(uint32_t held, int8_t leftX, int8_t leftY, int8_t rightX, int8_t rightY);

/* From the render thread's Acquire hook, with the render holder. */
void ol_core_render(void *holder);

/* From the ImageCreator hook. Returns a GFx image for one of the menu's own URLs, or nullptr to let
 * the game handle it. */
void *ol_core_image(void *creator, void *args, void *url);

/* From the hook on every playing sound of the game, on its audio threads. `hasSamples` is what the game's own routine
 * returned. */
void ol_core_sound(void *sound, bool hasSamples);

/* The loader writes the address of the host table here once everything is in place, and the first hook that runs
 * starts the core. */
extern const Host *ol_boot_host;
}

} // namespace ol
