#pragma once

/* The game slows down by itself, such as while the weapon wheel is open. Alone that is fine, but together with others
 * it has to go on at the same speed for everybody. */
namespace lan {

/* Call it in every frame of a game with others. 1 is the normal speed. */
void keepGameSpeed(float scale);

/* The game may slow down again. */
void forgetGameSpeed();

} // namespace lan
