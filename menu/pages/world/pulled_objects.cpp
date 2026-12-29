#include "world/pulled_objects.hpp"

#include "common/entity_data.hpp"

using namespace ol;

namespace {

PulledObjects *looking; /* the one that goes through the objects now */

} // namespace

void PulledObjects::update(const Vec3 &center, float reach, Pull pull) {
    constexpr uint32_t framesBetween = 15;
    center_ = center;
    reach_ = reach;
    if (frameNumber() % framesBetween == 0) {
        forgetGone();
        nearest_.clear();
        looking = this;
        const float fromPlayer = reach + center.distance(Player::current().position());
        eachObjectNear(EntityKind::Object, fromPlayer, [](uintptr_t object) { looking->consider(object); });
        for (const Near &each : nearest_) {
            add(each.object);
        }
    }
    for (const Pulled &each : objects_) {
        menu::natives::entityWake.call(each.entity); /* the game leaves them asleep until something touches them */
        pull(each.entity);
    }
}

/* What is far away makes room for others. */
void PulledObjects::forgetGone() {
    const float far = 3.0F * reach_;
    for (int32_t i = objects_.size() - 1; i >= 0; i--) {
        const bool isGone = objects_[i].entity.object() != objects_[i].object || isRemoved(objects_[i].object);
        if (isGone || objects_[i].entity.distanceTo(center_) > far) {
            objects_.remove(i);
        }
    }
}

bool PulledObjects::has(uintptr_t object) const {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Pulled &each : objects_) {
        if (each.object == object) {
            return true;
        }
    }
    return false;
}

/* What somebody holds stays with them. */
void PulledObjects::consider(uintptr_t object) {
    const float distance = objectPosition(object).distance(center_);
    if (distance > reach_ || (nearest_.isFull() && distance >= nearest_[nearest_.size() - 1].distance) ||
        isAttached(object) || has(object)) {
        return;
    }
    int32_t place = nearest_.size();
    while (place > 0 && nearest_[place - 1].distance > distance) {
        place--;
    }
    if (nearest_.isFull()) {
        nearest_.remove(nearest_.size() - 1);
    }
    nearest_.insert(place, {.object = object, .distance = distance});
}

void PulledObjects::add(uintptr_t object) {
    if (objects_.isFull()) {
        return;
    }
    if (const Entity entity = Entity::of(object); entity.handle()) {
        objects_.add({.entity = entity, .object = object});
    }
}
