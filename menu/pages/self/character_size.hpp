#pragma once

#include "common/pose.hpp"

/* Giant and tiny people. Only the picture changes: they are hit and bump into things as always. */
namespace characterSize {

/* Whether apply has something to do. */
bool isOn();

/* What can only be changed after the game has worked out where everybody is: at the end of the camera's update,
 * possibly on another thread. */
void apply();

/* What the camera needs to look at a player of another size. */
struct View {
    uintptr_t object = 0; /* or 0 for nobody */
    float factor = 1.0F;
    float ground = -1.0F; /* metres, from the middle of the player */
    float head = 0.0F;    /* the same, and where it really is now */
    bool isFirstPerson = false;
    uint64_t since = 0; /* when it was worked out, in microseconds */
};
View view(bool isFirstPerson);

inline constexpr auto needs =
    ol::listOf<poses::needs, ol::nearbyNeeds, ol::natives::pedVehicle, menu::addresses::gameCamera,
               menu::addresses::gameCameraClass, menu::values::gameCameraView>;

} // namespace characterSize

extern const ol::Page characterSizePage;
extern const ol::Feature characterSizeFeature;
