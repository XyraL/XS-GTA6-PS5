#pragma once

#include "ol/ol.hpp"

/* FPV & attack drone */
extern const ol::Page dronePage;
extern const ol::Feature droneFeature;

/* The camera of cameraFeature shows what it sees. */
namespace drone {

extern bool isOn;

struct Pose {
    ol::Vec3 place;
    float pitch = 0.0F;
    float yaw = 0.0F;
    float roll = 0.0F;
};

/* Above the player's head. */
void start(const ol::Vec3 &player, float yaw);

/* Every frame. Returns false when the flight is over. */
bool fly(float seconds, Pose &pose);

/* Whatever the reason: the game gets the buttons back. */
void land();

/* What the pilot asked for with the button that ended the flight. */
void afterFlight();

} // namespace drone
