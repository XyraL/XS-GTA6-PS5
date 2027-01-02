#pragma once

#include "ol/types.hpp"

/* The look of the menu and the buttons that open it. Pages may change `config` directly: the menu
 * follows it every frame, and it is saved with the other settings. */

namespace ol {

/* The side of the screen the menu is on, in the order of anchorNames. */
enum class Anchor : int32_t { Right, Centre, Left };

/* How the menu is arranged, in the order of menuStyleNames. */
enum class MenuStyle : int32_t {
    Classic,    /* one panel, which starts with the first page */
    Categories, /* the first page stays beside the others, and L1 and R1 choose from it */
    Dock,       /* the same with a narrow panel, which has only the icons of the first page */
};

/* How the rows and controls look, in the order of rowStyleNames. */
enum class RowStyle : int32_t {
    Bars,  /* a bar behind the title and the selected row, as wide as the panel */
    Cards, /* each row on a rounded card, and a bright edge around the panel */
};

/* Where the line is that tells what the buttons do, in the order of hintPlaceNames. */
enum class HintPlace : int32_t { Off, UnderMenu, ScreenBottom };

/* What has a color. The bars and controls run from one color at their left edge to another at their right. */
enum class ColoredPart : int32_t {
    TitleBarLeft,
    TitleBarRight,
    SelectionLeft,
    SelectionRight,
    ControlsLeft,
    ControlsRight,
    Background,
    TitleText,
    HeadingText,
    RowText,
    ValueText,
    Icons, /* that have no color of their own */
};

inline constexpr int32_t coloredPartCount = static_cast<int32_t>(ColoredPart::Icons) + 1;

/* Sizes are on a stage of 3840 by 2160, at a scale of 100%. */
struct Theme {
    int32_t style;    /* index into menuStyleNames */
    int32_t rowStyle; /* index into rowStyleNames */
    int32_t scale;    /* percent */
    int32_t width;
    int32_t rows; /* most rows shown at once */
    int32_t header;
    int32_t row;
    int32_t radius;
    int32_t anchor; /* index into anchorNames */
    int32_t offsetX;
    int32_t offsetY;
    int32_t accent;                    /* index into accents */
    int32_t picture;                   /* index into headerNames: at first the one of the accent */
    uint32_t colors[coloredPartCount]; /* by ColoredPart, or noColor for the one of the accent */
    int32_t barOpacity;                /* percent, like the other */
    int32_t backgroundOpacity;
    int32_t titleFont; /* index into fontNames */
    int32_t rowFont;
    int32_t hints; /* index into hintPlaceNames */
    bool showsHeader;
    bool showsFooter;
    bool showsScrollbar;
    bool showsIcons;        /* on the rows */
    bool showsPictures;     /* beside the menu */
    bool showsExplanations; /* of the selected row, under the menu */
    bool moves;             /* the mark of the selected row glides, and the menu slides in */
};

struct Config {
    int32_t openLeft;    /* index into openLeftNames */
    int32_t openRight;   /* index into openRightNames */
    bool search;         /* on the shown page, with R3 */
    bool systemKeyboard; /* in place of our own */
    bool autoUpdate;     /* the loader looks for a newer version */
    Theme theme;
};

extern Config config;

inline constexpr int32_t mostRows = 19;

/* The ranges of the numbers in Theme, with the normal look as initial values. */
namespace layout {

inline constexpr IntRange scale = {.min = 80, .max = 150, .step = 5, .initial = 115};
inline constexpr IntRange width = {.min = 560, .max = 1000, .step = 20, .initial = 700};
inline constexpr IntRange rows = {.min = 6, .max = mostRows, .step = 1, .initial = mostRows};
inline constexpr IntRange header = {.min = 70, .max = 300, .step = 10, .initial = 190};
inline constexpr IntRange row = {.min = 44, .max = 80, .step = 2, .initial = 56};
inline constexpr IntRange radius = {.min = 0, .max = 40, .step = 2, .initial = 15};
inline constexpr IntRange offsetX = {.min = -1600, .max = 1600, .step = 20, .initial = 0};
inline constexpr IntRange offsetY = {.min = -260, .max = 1200, .step = 10, .initial = 0};
inline constexpr IntRange barOpacity = {.min = 0, .max = 100, .step = 5, .initial = 35};
inline constexpr IntRange backgroundOpacity = {.min = 0, .max = 100, .step = 5, .initial = 40};

} // namespace layout

/* For choice items. */
extern const char *const menuStyleNames[];
extern const char *const rowStyleNames[];
extern const char *const anchorNames[];
extern const char *const hintPlaceNames[];
extern const char *const coloredPartNames[];
extern const char *const fontNames[];
extern const char *const openLeftNames[];
extern const char *const openRightNames[];

/* Sizes, position and what is shown, without the colors and buttons. */
void resetLayout();

/* Back to the colors of the accent. */
void resetColorsAndFonts();

/* The color a part has now. */
uint32_t colorOf(const Theme &theme, ColoredPart part);

/* The colors of a theme (0xRRGGBB): of the bars and controls at their left and right edges, of the background, and of
 * all texts. Headings and values are like the other texts, and icons are white, unless they have a color here. */
struct Accent {
    uint32_t left = 0;
    uint32_t right = 0;
    uint32_t background = 0x0A0A0A;
    uint32_t text = 0xFFFFFF;
    uint32_t heading = noColor;
    uint32_t value = noColor;
    uint32_t icon = noColor;
    int32_t picture = 0; /* at the top of the menu: a place in menu/assets/headers */
};

/* Provided by menu/theme.cpp: the color themes to choose from, in the same order. The names end with nullptr. */
extern const Accent accents[];
extern const char *const accentNames[];

/* Also there: "the one of the theme", and then a name for each picture in menu/assets/headers. */
extern const char *const headerNames[];

/* The place of the picture at the top of the menu now. */
int32_t headerPicture(const Theme &theme);

} // namespace ol
