#pragma once

#include "ol/ol.hpp"

/* More gore: a hit tears a wound open where it lands, it goes on bleeding, and a kill throws the body. */
namespace gore {

extern bool isOn;
extern int32_t throwSpeed; /* metres per second */
extern const ol::IntRange throwRange;

/* Somebody near the player lost health in this frame, or died from it. */
void hurt(const ol::Person &person, int32_t lost, bool isDead);

} // namespace gore

extern const ol::Feature goreFeature;

inline constexpr auto goreNeeds = ol::listOf<ol::Entity::velocityNeeds, menu::natives::entityBonePosition>;
