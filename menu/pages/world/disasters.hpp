#pragma once

#include "ol/ol.hpp"

/* Natural disasters */
extern const ol::Page disastersPage;

/* --- What they share with other pages --------------------------------------------------------- */

/* These count for one frame, and then the choice of the player is back. */
namespace waterLevel {
void useNow(float metres);
}
namespace windSpeed {
void useNow(float metresPerSecond);
}
namespace powerCut {
void useNow();
}
namespace groundShake {
void useNow(float amount);
}

/* --- Tornado ---------------------------------------------------------------------------------- */

namespace tornado {

extern bool isOn;
extern int32_t strength;
extern int32_t many;
extern bool follows;
extern bool takesPlayer;
extern const ol::IntRange strengthRange;
extern const ol::IntRange manyRange;

/* One more, which crosses the city near the player and then ends. */
void send();
void endAll();

} // namespace tornado
extern const ol::Feature tornadoFeature;

/* --- Earthquake ------------------------------------------------------------------------------- */

namespace earthquake {

extern int32_t size; /* on the scale that everybody knows */
extern bool keepsComing;
extern bool cutsPower;
extern bool startsFires;
extern const ol::IntRange sizeRange;

void start();
void stop();

} // namespace earthquake
extern const ol::Feature earthquakeFeature;

/* --- Hurricane -------------------------------------------------------------------------------- */

namespace hurricane {

extern bool isOn;
extern int32_t flood; /* metres */
extern bool hasTornadoes;
extern const ol::IntRange floodRange;

void changed();

} // namespace hurricane
extern const ol::Feature hurricaneFeature;
