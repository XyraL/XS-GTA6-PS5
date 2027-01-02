#pragma once

#include "common/screen_box.hpp"
#include "common/skeleton.hpp"

/* What the others shoot, so that everybody can see it. */
namespace lan {

extern bool showsTrails;

/* A bullet, the flash at the gun and a short line of light on its way. It hurts nobody: each player says themselves
 * what they have hit. */
void showShot(const ol::Person &shooter, ol::Weapon weapon, const ol::Vec3 &at);

/* Call it in every frame. */
void updateShots(const ol::Player &player);
void forgetShots();

inline constexpr auto trailNeeds = ol::listOf<screenBoxNeeds>;

} // namespace lan
