#pragma once

#include "ol/ol.hpp"

/* How something is turned in the world. */
namespace lan {

constexpr ol::Vec3 vectorOf(const xl_vector &vector) {
    return {.x = vector.x, .y = vector.y, .z = vector.z};
}

constexpr xl_vector packed(const ol::Vec3 &vector) {
    return {vector.x, vector.y, vector.z};
}

/* Where its right side, its nose and its roof point, each one metre long. */
struct Axes {
    ol::Vec3 right = {.x = 1.0F};
    ol::Vec3 forward = {.y = 1.0F};
    ol::Vec3 up = {.z = 1.0F};

    static Axes of(const ol::Entity &entity);
    static Axes of(const xl_rotation &rotation);

    [[nodiscard]] xl_rotation rotation() const;

    /* 1 when both are turned the same way, and -1 when they are turned half around. */
    [[nodiscard]] float likeness(const Axes &other) const;

    /* The way from here to the other one: the axis to turn around, as long as the angle in radians, for small ones. */
    [[nodiscard]] ol::Vec3 turnTo(const Axes &other) const;
};

/* Turns it at once. Somebody or something that moves stands still after it. */
void turnAtOnce(const ol::Entity &entity, const Axes &wanted);

} // namespace lan
