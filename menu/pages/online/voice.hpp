#pragma once

#include "ol/ol.hpp"

/* Talking with those who are near, and over the radio. */
namespace lan {

extern const ol::Page voicePage;

/* Whether this player is heard right now. */
bool isTalking(int32_t player);

} // namespace lan

extern const ol::Feature voiceFeature;
