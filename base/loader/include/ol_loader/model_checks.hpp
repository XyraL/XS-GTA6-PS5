#pragma once

#include <cstdint>
#include <span>

#include "ol_loader/game.hpp"

/* What has to be right before the core uses the game's own streaming for the user's models. */

namespace ol::loader {

/* Whether code can start between these bytes: after the end of something, or with what most functions of the game begin
 * with. */
bool isFunctionStart(std::span<const uint8_t> before, std::span<const uint8_t> after);

/* Looks at each function that the core would call, and logs how it starts. Only reads. Returns what is wrong, or
 * nullptr. */
const char *checkModelFunctions(const Game &game);

} // namespace ol::loader
