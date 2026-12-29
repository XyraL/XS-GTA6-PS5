#pragma once

#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cmath>
#include <cstring>

using FirstPersonSet = ol::test::Recorded<menu::natives::firstPersonSet>;
using FirstPersonOn = ol::test::Recorded<menu::natives::firstPersonOn>;
using GameCameraShown = ol::test::Recorded<menu::natives::gameCameraShown>;

/* The camera of the game, which looks north and is widened by the menu. Like the game it keeps its position as the place
 * in a square of 32 metres, with the numbers of the square behind it. */
struct FakeCamera {
    using Finish = void(void *camera);

    static constexpr size_t viewField = 0x20;
    static constexpr float normalField = 50.0F;
    static constexpr float squareSize = 32.0F;
    static constexpr ol::Vec3 normalPlace = {.x = 5.0F, .y = 5.0F, .z = 5.0F};
    static inline float field;    /* what the game wants now, in degrees */
    static inline ol::Vec3 place; /* and where, in the world */

    const void *functions;
    alignas(16) uint8_t unknown[viewField - 16];
    ol::Vec3 right, forward, up, position;
    float unknown2[4];
    float fieldOfView;

    static void finish(void *camera) {
        auto &self = *static_cast<FakeCamera *>(camera);
        self.forward = {.y = 1.0F};
        const auto east = static_cast<int16_t>(std::floor(place.x / squareSize));
        const auto north = static_cast<int16_t>(std::floor(place.y / squareSize));
        const int16_t square[] = {east, north};
        self.position = {.x = place.x - (squareSize * east), .y = place.y - (squareSize * north), .z = place.z};
        std::memcpy(&self.position.w, square, sizeof square);
        self.fieldOfView = field;
    }

    /* As the game does in each frame. */
    void update() { static_cast<Finish *const *>(functions)[14](this); }

    /* What the game shows then. */
    [[nodiscard]] ol::Vec3 world() const {
        int16_t square[2];
        std::memcpy(square, &position.w, sizeof square);
        return {.x = position.x + (squareSize * square[0]), .y = position.y + (squareSize * square[1]), .z = position.z};
    }

    [[nodiscard]] bool isNormal() const { return functions == normalTable + 2; }

    static inline Finish *normalTable[26];

    static FakeCamera &use() {
        static FakeCamera camera;
        field = normalField;
        place = normalPlace;
        static const FakeCamera *pointer = &camera;
        normalTable[2 + 14] = finish;
        camera.functions = normalTable + 2;
        ol::test::put(menu::addresses::gameCamera, &pointer);
        ol::test::put(menu::addresses::gameCameraClass, normalTable + 2);
        ol::test::put(menu::values::gameCameraView, viewField);
        FirstPersonSet::use();
        FirstPersonOn::use();
        GameCameraShown::use();
        GameCameraShown::result = 1;
        return camera;
    }
};
