#pragma once

#include "misc/film_look.hpp"

/*
 * A film look as a text that people can share and change:
 *
 *     [look]
 *     name = Night Drive
 *     contrast = 20
 *     blue = 120
 *     vignette = off
 */

inline constexpr int32_t lookNameSize = 41;

struct FilmLookFile {
    FilmLook look; /* a value that is not in the file changes nothing */
    char name[lookNameSize] = {};
    char author[lookNameSize] = {};
    int32_t used = 0;    /* values of the look */
    int32_t skipped = 0; /* lines that make no sense here */
};

/* It is not a film look when none of its values was used. */
FilmLookFile readFilmLook(ol::List<const char> text);

void writeFilmLook(const FilmLookFile &file, ol::TextWriter &out);

/* Copies a name without what the game's texts would use for themselves, such as the colour in "~r~". */
void copyLookName(char (&out)[lookNameSize], const char *name, size_t length);
