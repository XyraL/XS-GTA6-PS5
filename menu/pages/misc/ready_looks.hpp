#pragma once

#include "misc/film_look.hpp"

/* The looks that the menu brings along. */

struct ReadyLook {
    const char *name;
    const char *about;
    uint32_t color; /* of its icon */
    FilmLook look;
};

namespace readyLooks {

inline constexpr ReadyLook clean = {
    .name = "Clean",
    .about = "Clear and sharp, without dark corners and with little glow",
    .color = 0xf2f4f7,
    .look = {.contrast = 8,
             .highlights = -10,
             .shadows = 54,
             .saturation = 52,
             .lensFlare = 30,
             .bloom = 36,
             .sharpness = 18,
             .noVignette = true},
};

inline constexpr ReadyLook postcard = {
    .name = "Postcard",
    .about = "Blue sky, green palms: a little more of every colour",
    .color = 0x2fa8ff,
    .look = {.exposure = 6,
             .contrast = 12,
             .temperature = 8,
             .shadows = 56,
             .saturation = 62,
             .sharpness = 12,
             .colour = 115},
};

inline constexpr ReadyLook goldenHour = {
    .name = "Golden Hour",
    .about = "Warm light, as shortly before the sun goes down",
    .color = 0xffb347,
    .look = {.highlights = 6,
             .temperature = 30,
             .tint = 4,
             .shadows = 54,
             .saturation = 54,
             .lensFlare = 60,
             .bloom = 62,
             .red = 110,
             .blue = 85},
};

inline constexpr ReadyLook coldMorning = {
    .name = "Cold Morning",
    .about = "Pale and blue, with soft light",
    .color = 0xa9c8e6,
    .look = {.contrast = -10,
             .highlights = 8,
             .temperature = -26,
             .saturation = 42,
             .gamma = 54,
             .bloom = 60,
             .red = 90,
             .blue = 110},
};

inline constexpr ReadyLook storm = {
    .name = "Storm",
    .about = "Dark and grey, as if the rain comes any minute",
    .color = 0x6f7f86,
    .look = {.exposure = -16,
             .contrast = 18,
             .highlights = -14,
             .temperature = -10,
             .tint = -8,
             .shadows = 46,
             .saturation = 42,
             .sharpness = 14,
             .red = 95,
             .colour = 70},
};

inline constexpr ReadyLook deepBlack = {
    .name = "Deep Black",
    .about = "Dark parts become really black; made for OLED screens",
    .color = 0x2a2a2e,
    .look = {.exposure = 8, .contrast = 18, .highlights = 4, .shadows = 30, .saturation = 57, .bloom = 45},
};

inline constexpr ReadyLook nightDrive = {
    .name = "Night Drive",
    .about = "Deep shadows, cold blue and lamps that glow",
    .color = 0x2b4fd8,
    .look = {.exposure = 8,
             .contrast = 22,
             .temperature = -14,
             .shadows = 40,
             .saturation = 60,
             .bloom = 72,
             .red = 85,
             .green = 100,
             .blue = 120},
};

inline constexpr ReadyLook heat = {
    .name = "Heat",
    .about = "Burning sun, yellow sand and hardly any blue",
    .color = 0xff7a2b,
    .look = {.exposure = 8,
             .contrast = 14,
             .highlights = 20,
             .temperature = 40,
             .tint = 6,
             .saturation = 48,
             .bloom = 70,
             .red = 115,
             .blue = 70},
};

inline constexpr ReadyLook steel = {
    .name = "Steel",
    .about = "Hard contrast and almost no colour, as in a war film",
    .color = 0x9aa3ab,
    .look =
        {.contrast = 28, .highlights = 10, .temperature = -6, .shadows = 47, .sharpness = 26, .grain = 8, .colour = 40},
};

inline constexpr ReadyLook nightShift = {
    .name = "Night Shift",
    .about = "The green light of an empty petrol station",
    .color = 0x6fbf73,
    .look = {.contrast = 14,
             .temperature = 4,
             .tint = -34,
             .shadows = 48,
             .saturation = 44,
             .bloom = 58,
             .grain = 10,
             .red = 90,
             .green = 110,
             .blue = 90},
};

inline constexpr ReadyLook moonlight = {
    .name = "Moonlight",
    .about = "Turns the day into a blue night",
    .color = 0x5b78d6,
    .look = {.exposure = -14,
             .contrast = 12,
             .highlights = 10,
             .temperature = -36,
             .red = 75,
             .green = 95,
             .blue = 130,
             .colour = 60},
};

inline constexpr ReadyLook noir = {
    .name = "Noir",
    .about = "Black and white with hard shadows and some grain",
    .color = 0x8a8a8a,
    .look = {.exposure = 6, .contrast = 34, .shadows = 43, .saturation = 0, .sharpness = 10, .grain = 20, .colour = 0},
};

inline constexpr ReadyLook oldPhoto = {
    .name = "Old Photo",
    .about = "Brown and grainy, a hundred years old",
    .color = 0xb08d57,
    .look = {.contrast = -4,
             .shadows = 56,
             .saturation = 0,
             .gamma = 53,
             .grain = 24,
             .red = 115,
             .green = 95,
             .blue = 70,
             .colour = 0},
};

inline constexpr ReadyLook oldTape = {
    .name = "Old Tape",
    .about = "A worn video tape: coloured edges, noise and glow",
    .color = 0xc64fd0,
    .look = {.contrast = -12,
             .tint = 10,
             .shadows = 57,
             .saturation = 62,
             .gamma = 53,
             .bloom = 64,
             .grain = 24,
             .aberration = 42},
};

inline constexpr ReadyLook washedFilm = {
    .name = "Washed Film",
    .about = "Faded colours and grey instead of black",
    .color = 0xb7aea3,
    .look = {.contrast = -20,
             .highlights = -8,
             .temperature = 10,
             .shadows = 64,
             .saturation = 40,
             .grain = 14,
             .colour = 80},
};

inline constexpr ReadyLook seventies = {
    .name = "Seventies",
    .about = "Yellow and brown, with the grain of old film",
    .color = 0xc9a227,
    .look = {.contrast = -10,
             .temperature = 18,
             .tint = -12,
             .shadows = 58,
             .grain = 18,
             .red = 110,
             .green = 100,
             .blue = 70,
             .colour = 80},
};

inline constexpr ReadyLook pastel = {
    .name = "Pastel",
    .about = "Soft pink and light blue, nothing is really dark",
    .color = 0xf3a6c8,
    .look = {.contrast = -18,
             .shadows = 62,
             .saturation = 56,
             .gamma = 54,
             .bloom = 68,
             .red = 115,
             .green = 95,
             .blue = 120},
};

inline constexpr ReadyLook neonRush = {
    .name = "Neon Rush",
    .about = "Very strong pink, purple and blue; best at night",
    .color = 0xff2fa0,
    .look = {.contrast = 22, .saturation = 68, .bloom = 74, .red = 115, .green = 85, .blue = 125, .colour = 125},
};

inline constexpr ReadyLook deepSea = {
    .name = "Deep Sea",
    .about = "Everything is turquoise, as under water",
    .color = 0x1fc4c9,
    .look = {.contrast = 8, .temperature = -40, .saturation = 52, .bloom = 62, .red = 60, .green = 105, .blue = 120},
};

inline constexpr ReadyLook redLight = {
    .name = "Red Light",
    .about = "One colour only: red",
    .color = 0xe03434,
    .look = {.contrast = 18, .red = 140, .green = 60, .blue = 55, .colour = 30},
};

inline constexpr const ReadyLook *all[] = {&clean,     &postcard,   &goldenHour, &coldMorning, &storm,
                                           &deepBlack, &nightDrive, &heat,       &steel,       &nightShift,
                                           &moonlight, &noir,       &oldPhoto,   &oldTape,     &washedFilm,
                                           &seventies, &pastel,     &neonRush,   &deepSea,     &redLight};

} // namespace readyLooks
