#include "online/axes.hpp"

using namespace ol;

namespace lan {

namespace {

constexpr Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

float positiveRoot(float square) {
    return square > 0.0F ? __builtin_sqrtf(square) : 0.0F;
}

} // namespace

Axes Axes::of(const Entity &entity) {
    Axes axes = {.right = entity.right(), .forward = entity.forward()};
    axes.up = cross(axes.right, axes.forward);
    return axes;
}

Axes Axes::of(const xl_rotation &r) {
    return {
        .right = {.x = 1.0F - (2.0F * ((r.y * r.y) + (r.z * r.z))),
                  .y = 2.0F * ((r.x * r.y) + (r.z * r.w)),
                  .z = 2.0F * ((r.x * r.z) - (r.y * r.w))},
        .forward = {.x = 2.0F * ((r.x * r.y) - (r.z * r.w)),
                    .y = 1.0F - (2.0F * ((r.x * r.x) + (r.z * r.z))),
                    .z = 2.0F * ((r.y * r.z) + (r.x * r.w))},
        .up = {.x = 2.0F * ((r.x * r.z) + (r.y * r.w)),
               .y = 2.0F * ((r.y * r.z) - (r.x * r.w)),
               .z = 1.0F - (2.0F * ((r.x * r.x) + (r.y * r.y)))},
    };
}

/* Divides by the largest part, which is never close to 0. */
xl_rotation Axes::rotation() const {
    const float w = positiveRoot(1.0F + right.x + forward.y + up.z) / 2.0F;
    const float x = positiveRoot(1.0F + right.x - forward.y - up.z) / 2.0F;
    const float y = positiveRoot(1.0F - right.x + forward.y - up.z) / 2.0F;
    const float z = positiveRoot(1.0F - right.x - forward.y + up.z) / 2.0F;
    const float aroundX = forward.z - up.y;
    const float aroundY = up.x - right.z;
    const float aroundZ = right.y - forward.x;
    if (w >= x && w >= y && w >= z) {
        const float part = 0.25F / w;
        return {aroundX * part, aroundY * part, aroundZ * part, w};
    }
    if (x >= y && x >= z) {
        const float part = 0.25F / x;
        return {x, (right.y + forward.x) * part, (up.x + right.z) * part, aroundX * part};
    }
    if (y >= z) {
        const float part = 0.25F / y;
        return {(right.y + forward.x) * part, y, (forward.z + up.y) * part, aroundY * part};
    }
    const float part = 0.25F / z;
    return {(up.x + right.z) * part, (forward.z + up.y) * part, z, aroundZ * part};
}

float Axes::likeness(const Axes &other) const {
    return (right.dot(other.right) + forward.dot(other.forward) + up.dot(other.up) - 1.0F) / 2.0F;
}

Vec3 Axes::turnTo(const Axes &other) const {
    return (cross(right, other.right) + cross(forward, other.forward) + cross(up, other.up)) * 0.5F;
}

void turnAtOnce(const Entity &entity, const Axes &wanted) {
    const Vec3 &nose = wanted.forward;
    if (!menu::natives::entitySetRotation.isKnown()) {
        menu::natives::entitySetHeading.call(entity, headingOf(nose.x, nose.y) / degree);
        return;
    }
    constexpr int32_t order = 2;
    const Vec3 angles = {
        .x = headingOf(-nose.z, nose.horizontalLength()),
        .y = headingOf(wanted.right.z, wanted.up.z),
        .z = headingOf(nose.x, nose.y),
    };
    menu::natives::entitySetRotation.call(entity, angles, order, false);
}

} // namespace lan
