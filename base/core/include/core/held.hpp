#pragma once

#include "ol/memory.hpp"

/* The numbers of memory::hold. */

namespace ol {

void resetHeld();

/* At the end of a frame: what it asked for stays until the end of the next one. */
void publishHeld();

/* From every hook, on any thread. */
void writeHeld();

} // namespace ol
