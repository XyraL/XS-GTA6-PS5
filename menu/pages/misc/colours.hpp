#pragma once

#include "misc/film_look.hpp"

/* Colours: ready looks, and more or less red, green and blue */
extern const ol::Page coloursPage;
extern const ol::Feature coloursFeature;

/* Its row "Look" comes on top of the sliders. This is a film look that has both in its sliders. */
FilmLook withColourRow(FilmLook sliders);
void turnOffColourRow();
