#pragma once

#include "ol/types.hpp"

namespace ol {

/* A function of the game that scripts can call. The id is the same in every version, on every platform. */
struct GameNative {
    uint64_t id;
    uint64_t handler;
};

/*
 * What mods that were made for the PC need, from the loader: memory in which code can run, next to the game, and all of
 * the functions that they may ask for. There is none of it when the loader starts without mods in the folder, as it
 * takes memory from the game, or in a copy of the game that hides its code, where no more code can be added.
 */
struct ModRoom {
    uint8_t *bytes;
    size_t size;
    const GameNative *natives; /* sorted by id */
    int32_t nativeCount;
    bool isPossible; /* in this copy of the game */
};

} // namespace ol
