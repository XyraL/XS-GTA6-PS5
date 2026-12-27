#pragma once

#include "ol/ol.hpp"

/* Performance mode: less for the console to do. The pages that own what it changes look at this. */
extern bool performanceMode;

inline constexpr int32_t performanceTraffic = 40; /* percent, or what the player chose when that is less */
inline constexpr int32_t performancePeople = 50;
