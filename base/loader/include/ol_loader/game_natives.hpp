#pragma once

#include <vector>

#include "core/mod_room.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

/*
 * Looks through the game's code for the functions that scripts can call, sorted by id. The game has no list of them,
 * but each one starts by testing the count of its arguments, and writes its own id when that is negative. Takes a
 * moment, and only reads.
 */
std::vector<GameNative> findNatives(const Process &process, uint64_t start, uint64_t end);

/* Where one of them is, or 0 when it was not found. */
uint64_t handlerOf(const std::vector<GameNative> &natives, uint64_t id);

} // namespace ol::loader
