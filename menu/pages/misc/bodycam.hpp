#pragma once

#include "misc/camera_mount.hpp"

/* Bodycam: the picture of a police camera on the chest, or behind the windscreen of a car. */

extern const ol::Page bodycamPage;
extern const ol::Feature bodycamFeature;

namespace bodycam {

/* What the other parts of the menu add to the picture. All of it is nothing while the bodycam is off. */

/* Where the camera is now. */
CameraMount mount();
bool isShowing();

/* The screen effect that looks like its lens, or 0. */
uint32_t lens();
int32_t lensStrength(); /* percent */

/* How much the hands of the game's own camera shake, from 0 to 3. */
float shake();

/* Dots, coloured edges and pale colours. */
bool looksCheap();

/* How far the game's own camera is from what the bodycam sits on. The camera's thread tells this. */
void cameraIsAway(float metres);

} // namespace bodycam
