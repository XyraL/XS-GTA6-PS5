#pragma once

#include "common/fixed_list.hpp"

#include "ol/ol.hpp"

/* The objects near a place where something moves them, such as chairs and bins. There can be more around than the game
 * has handles for, so only the nearest ones. */
class PulledObjects {
  public:
    using Pull = void (*)(const ol::Entity &object);

    /* Every frame. Calls `pull` for each of them. */
    void update(const ol::Vec3 &center, float reach, Pull pull);

    void clear() { objects_.clear(); }

  private:
    struct Pulled {
        ol::Entity entity;
        uintptr_t object = 0;
    };

    struct Near {
        uintptr_t object = 0;
        float distance = 0.0F;
    };

    void forgetGone();
    [[nodiscard]] bool has(uintptr_t object) const;
    void consider(uintptr_t object);
    void add(uintptr_t object);

    static constexpr int32_t most = 128;

    ol::Vec3 center_;
    float reach_ = 0.0F;
    FixedList<Pulled, most> objects_;
    FixedList<Near, most> nearest_; /* those that are not pulled yet */
};

inline constexpr auto pulledObjectNeeds =
    ol::listOf<ol::nearbyNeeds, ol::Entity::velocityNeeds, menu::addresses::entityAttachment,
               menu::natives::entityWake>;
