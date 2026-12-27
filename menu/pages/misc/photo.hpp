#pragma once

#include "ol/ol.hpp"

/* Photo mode: a camera to fly with, while the game nearly stands still. */
extern bool photoMode;
extern int32_t photoTilt;  /* degrees */
extern int32_t photoZoom;  /* percent of the normal field of view */
extern int32_t photoSpeed; /* of the camera, in metres per second */

extern const ol::Page photoPage;
extern const ol::Feature photoFeature;
