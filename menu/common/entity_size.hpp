#pragma once

#include "ol/ol.hpp"

/*
 * How big something is drawn. The game keeps it next to where the thing is: the fourth numbers of its directions say
 * how much bigger than normal it is, and 0 is normal. Across is in the one of forward, upwards in the one of up.
 */
struct EntitySize {
    float across = 0.0F;
    float upwards = 0.0F;

    [[nodiscard]] EntitySize plus(float more) const { return {.across = across + more, .upwards = upwards + more}; }

    static uintptr_t acrossOf(uintptr_t object) {
        return object + ol::values::entityForward.get() + offsetof(ol::Vec3, w);
    }

    static uintptr_t upwardsOf(uintptr_t object) { return acrossOf(object) + sizeof(ol::Vec3); }

    /* What the game had there. A size from an earlier start of the menu is not the game's. */
    static EntitySize ownOf(uintptr_t object) {
        return {.across = ownPart(ol::memory::read<float>(acrossOf(object))),
                .upwards = ownPart(ol::memory::read<float>(upwardsOf(object)))};
    }

    void writeTo(uintptr_t object) const {
        ol::memory::write<float>(acrossOf(object), across);
        ol::memory::write<float>(upwardsOf(object), upwards);
    }

  private:
    static float ownPart(float value) {
        constexpr float least = 0.01F;
        constexpr float most = 10.0F;
        const float size = value < 0.0F ? -value : value;
        return size >= least && size <= most ? 0.0F : value;
    }
};

/* Draws things higher than they are. One that stands still keeps what is written, and must not go up a bit more each
 * time. For one thread at a time. */
class Lifts {
  public:
    void lift(uintptr_t object, float metres) {
        const uintptr_t place = object + ol::values::entityPlace.get() + offsetof(ol::Vec3, z);
        const auto now = ol::memory::read<float>(place);
        Lifted &last = of(object);
        const float own = last.object == object && last.ours == now ? last.own : now;
        last = {.object = object, .own = own, .ours = own + metres, .usedAt = ++time_};
        if (last.ours != now) {
            ol::memory::write<float>(place, last.ours);
        }
    }

  private:
    /* The height that the game gave it, and the one that it has from here. */
    struct Lifted {
        uintptr_t object = 0;
        float own = 0.0F;
        float ours = 0.0F;
        uint32_t usedAt = 0;
    };

    Lifted &of(uintptr_t object) {
        Lifted *oldest = lifted_;
        for (Lifted &one : lifted_) {
            if (one.object == object) {
                return one;
            }
            if (one.usedAt < oldest->usedAt) {
                oldest = &one;
            }
        }
        *oldest = {};
        return *oldest;
    }

    /* More than anybody lifts at once, so that the one that was not used for the longest time is never in use. */
    Lifted lifted_[128];
    uint32_t time_ = 0;
};
