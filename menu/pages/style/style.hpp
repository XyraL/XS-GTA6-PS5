#pragma once

#include "ol/ol.hpp"

/* Customize Menu: all that changes how the menu looks */
extern const ol::Page customizeMenuPage;

/* My looks: three places for looks that the player made. The numbers are for the settings. */
extern const ol::Page myLooksPage;
extern const ol::Feature myLooksFeature;
inline constexpr int32_t myLooks = 3;

/* Keeps how the menu looks now in one of the places. */
void keepLook(int32_t place);

/* Back to one of them. The menu stays on its side of the screen. Returns false when the place is empty. */
bool useKeptLook(int32_t place);

/* Finds the rows on the quick wheel again that are on another page since the menu is called Vexx. */
extern const ol::Feature movedRowsFeature;
