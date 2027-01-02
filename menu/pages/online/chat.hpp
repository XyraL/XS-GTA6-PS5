#pragma once

#include "ol/ol.hpp"

/* What the players write, and who comes and goes, in some lines on the screen. */
namespace lan {

/* `color` is that of the name. An empty name is for a note of the menu itself. */
void addLine(const char *name, uint32_t color, const char *text);

/* What somebody has said in the last seconds, for above their head, or "". */
void rememberSaid(int32_t player, const char *text);
const char *saidBy(int32_t player);

/* Call it in every frame. */
void showChat();
void clearChat();

/* Large, in the middle of the screen for some seconds. */
void announce(const char *text);

/* Asks for a line with the keyboard, and sends it. */
void writeChat();

} // namespace lan
