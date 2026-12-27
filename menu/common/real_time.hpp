#pragma once

#include "ol/ol.hpp"

/* Real seconds, which also pass in slow motion. A pause or a loading screen does not count. */
class RealTime {
  public:
    /* Since the last time it was asked, so ask once in each frame. */
    float passed() {
        constexpr uint64_t longest = 250'000; /* microseconds */
        const uint64_t now = ol::clockMicroseconds();
        const uint64_t passed = before_ != 0 && now > before_ ? now - before_ : 0;
        before_ = now;
        return static_cast<float>(passed < longest ? passed : longest) / 1'000'000.0F;
    }

  private:
    uint64_t before_ = 0;
};
