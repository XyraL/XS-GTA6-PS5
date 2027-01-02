#pragma once

#include "ol/game.hpp"
#include "ol/types.hpp"

namespace ol {

/* What the loader has found out about a newer version. It writes the version first. */
struct UpdateBox {
    char version[16];
    volatile uint32_t state; /* an UpdateState */
};

} // namespace ol
