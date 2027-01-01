#pragma once

#include "ol/ol.hpp"

/* Makes a file name of what the player typed, as PCs can have it too. From number 2 on, the number is a part of it. */
void writeFileName(char (&out)[ol::longestFileName + 1], const char *typed, int32_t number, const char *ending);
