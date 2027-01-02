#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "ol_loader/game.hpp"
#include "ol_loader/shared_memory.hpp"

/* The steps that put the core into the game, in order. Each logs what it did or what went wrong. There is another way
 * for a game that hides its code. */

namespace ol::loader {

/*
 * What gives the frames in a game that shows its code. A menu takes two calls in the game for it, and two of them
 * cannot have the same calls. So the small payload that runs beside another menu takes the scripts, whoever was there
 * first. A menu does the same when it finds the calls taken, see frame_calls.hpp.
 */
enum class FramesFrom : uint8_t { Calls, Scripts };

/*
 * Lets the game have the shared memory, close enough to its code for a call, and returns where. A small stub in unused
 * code space makes the game's own thread open it through the frame hook; both are restored afterwards. A game that
 * hides its code needs remote::map instead. With FramesFrom::Scripts, the hook may already belong to another menu.
 */
std::optional<uint64_t> mapNearCode(const Game &game, const SharedMemory &memory, FramesFrom frames);

/* Where the parts of the core are in the game. */
struct LoadedCore {
    static constexpr size_t trampolinesSize = 0x400;

    uint64_t trampolines; /* room for them */
    uint64_t codeHooks;   /* and for those of CodeHooks */
    uint64_t shared;      /* the SharedBlock */
    uint64_t tick;        /* the functions for the hooks */
    uint64_t pad;
    uint64_t render;
    uint64_t image;
    uint64_t sound;
    size_t codeSize; /* from the trampolines on, everything that is code */
};

/* Puts the core, its host table and the images in shared memory, and lets the game have it. In a game that hides its
 * code, the core cannot be run yet. */
std::optional<LoadedCore> loadCore(Game &game, FramesFrom frames);

/* Points the game's frame, controller, render, image and sound calls at the core. If one fails, those
 * already in place are undone. */
bool installHooks(const Game &game, const LoadedCore &core, FramesFrom frames);

/* The same for a game that hides its code. Lets the core run, and changes only addresses in the game's data. Its
 * scripts give the frames. */
bool installDataHooks(const Game &game, const LoadedCore &core);

} // namespace ol::loader
