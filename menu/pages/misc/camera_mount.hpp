#pragma once

#include "ol/ol.hpp"

/* A place on somebody or something, from where the game's camera looks in the direction that it has anyway. */
struct CameraMount {
    uintptr_t object = 0;     /* or 0 for the normal camera */
    ol::Vec3 place;           /* from the middle of the object, in metres to the right, forward and up */
    float ahead = 0.0F;       /* from there this far to where the camera looks, so that no body is in the way */
    float fieldOfView = 0.0F; /* degrees */
    uint64_t since = 0;       /* when it was worked out, in microseconds */
};

/* Something that one thread writes and another one reads. */
template <typename Value> class Handover {
  public:
    void write(const Value &value) {
        const uint32_t next = (current_ + 1) % slots;
        values_[next] = value;
        __atomic_store_n(&current_, next, __ATOMIC_RELEASE);
    }

    [[nodiscard]] Value read() const { return latest(); }

    /* Without a copy, for something big. Good for this frame. */
    [[nodiscard]] const Value &latest() const { return values_[__atomic_load_n(&current_, __ATOMIC_ACQUIRE)]; }

  private:
    static constexpr uint32_t slots = 4; /* so that the reader is long done when its one is written again */

    Value values_[slots] = {};
    uint32_t current_ = 0;
};
