#pragma once

#include "ol/ol.hpp"

/* A camera of the game's scripts, which shows the world instead of the normal one. */
class ScriptCamera {
  public:
    /* Returns false when the game has none left. */
    bool create() {
        constexpr uint32_t scripted = 0x19286a9;
        if (!menu::natives::cameraCreate.isKnown()) {
            return false;
        }
        number_ = menu::natives::cameraCreate.call<int32_t>(scripted, 0);
        return true;
    }

    void show() const {
        menu::natives::cameraActivate.call(number_, true);
        render(true);
    }

    void destroy() const {
        render(false);
        menu::natives::cameraDestroy.call(number_, 1);
    }

    void setPosition(const ol::Vec3 &position) const { menu::natives::cameraSetPosition.call(number_, position, 0); }

    void setRotation(float pitch, float yaw, float roll = 0.0F) const {
        constexpr int32_t turnOrder = 2;
        menu::natives::cameraSetRotation.call(number_, ol::Vec3{.x = pitch, .y = roll, .z = yaw}, turnOrder, 0);
    }

    /* These follow the player by themselves. */
    void attachAbove(const ol::Player &player, float above) const {
        menu::natives::cameraAttach.call(number_, player, ol::Vec3{.z = above}, false);
    }
    void lookAt(const ol::Player &player, float above) const {
        menu::natives::cameraLookAt.call(number_, player, ol::Vec3{.z = above}, true);
    }

  private:
    static void render(bool on) { menu::natives::cameraRender.call(on, 0, 0, true, 0, 0); }

    int32_t number_ = 0;
};

/* How far a stick is moved, between -1 and 1. */
inline float tilt(int32_t stick) {
    constexpr int32_t deadZone = 12;
    constexpr float most = 127.0F;
    return stick > deadZone || stick < -deadZone ? static_cast<float>(stick) / most : 0.0F;
}
