#include "xyral/xyral.hpp"

#include "style/style.hpp"

using namespace ol;

namespace {

/* All that makes a look. The names of the fields are those of Theme. */
struct Look {
    const char *name;
    const char *about;
    MenuStyle style;
    RowStyle rowStyle;
    const char *accent;
    int32_t scale;
    int32_t rows;
    int32_t row;
    int32_t radius;
    TextFont titleFont;
    int32_t barOpacity;
    int32_t backgroundOpacity;
    bool showsHeader;
    bool moves;
};

constexpr Look looks[] = {
    {
        .name = "Iced Out",
        .about = "The look of Vexx: gold and diamonds, icons at the side, L1 and R1 go through them",
        .style = MenuStyle::Dock,
        .rowStyle = RowStyle::Cards,
        .accent = "Iced Out",
        .scale = 115,
        .rows = 13,
        .row = 56,
        .radius = 24,
        .titleFont = TextFont::Bold,
        .barOpacity = 95,
        .backgroundOpacity = 74,
        .showsHeader = true,
        .moves = true,
    },
    {
        .name = "Vice Dock",
        .about = "Pink and violet, the look before the menu was called Vexx",
        .style = MenuStyle::Dock,
        .rowStyle = RowStyle::Cards,
        .accent = "XyraL",
        .scale = 115,
        .rows = 13,
        .row = 56,
        .radius = 24,
        .titleFont = TextFont::Bold,
        .barOpacity = 95,
        .backgroundOpacity = 74,
        .showsHeader = true,
        .moves = true,
    },
    {
        .name = "Neon Night",
        .about = "Pink and blue light, with titles in handwriting",
        .style = MenuStyle::Dock,
        .rowStyle = RowStyle::Cards,
        .accent = "Neon Sign",
        .scale = 115,
        .rows = 13,
        .row = 58,
        .radius = 34,
        .titleFont = TextFont::Handwriting,
        .barOpacity = 90,
        .backgroundOpacity = 60,
        .showsHeader = true,
        .moves = true,
    },
    {
        .name = "Stealth",
        .about = "Small and grey, without the picture, so that you see more of the game",
        .style = MenuStyle::Dock,
        .rowStyle = RowStyle::Cards,
        .accent = "Graphite",
        .scale = 95,
        .rows = 10,
        .row = 54,
        .radius = 16,
        .titleFont = TextFont::Condensed,
        .barOpacity = 80,
        .backgroundOpacity = 70,
        .showsHeader = false,
        .moves = true,
    },
    {
        .name = "Two panels",
        .about = "The names of all menus at the left, and their rows beside them",
        .style = MenuStyle::Categories,
        .rowStyle = RowStyle::Cards,
        .accent = "Ultraviolet",
        .scale = 110,
        .rows = mostRows,
        .row = 56,
        .radius = 24,
        .titleFont = TextFont::Bold,
        .barOpacity = 75,
        .backgroundOpacity = 70,
        .showsHeader = false, /* too wide for the panel with the names */
        .moves = true,
    },
    {
        .name = "One panel",
        .about = "Cards in one panel, which starts with the main menu",
        .style = MenuStyle::Classic,
        .rowStyle = RowStyle::Cards,
        .accent = "Chrome Sunset",
        .scale = 115,
        .rows = 15,
        .row = 56,
        .radius = 24,
        .titleFont = TextFont::Bold,
        .barOpacity = 95,
        .backgroundOpacity = 74,
        .showsHeader = true,
        .moves = true,
    },
    {
        .name = "First version",
        .about = "How the menu looked in its first test version",
        .style = MenuStyle::Classic,
        .rowStyle = RowStyle::Bars,
        .accent = "XyraL",
        .scale = layout::scale.initial,
        .rows = layout::rows.initial,
        .row = layout::row.initial,
        .radius = layout::radius.initial,
        .titleFont = TextFont::Condensed,
        .barOpacity = layout::barOpacity.initial,
        .backgroundOpacity = layout::backgroundOpacity.initial,
        .showsHeader = true,
        .moves = false,
    },
};

/* Goes up when the menu gets a new look, which then replaces the one in an older settings file once. */
constexpr int32_t newest = 2;
constexpr IntRange versions = {.min = 0, .max = newest, .step = 1, .initial = 0};
int32_t seenVersion;

int32_t accentNamed(const char *name) {
    for (int32_t i = 0; accentNames[i]; i++) {
        if (sameText(accentNames[i], name)) {
            return i;
        }
    }
    return 0;
}

void useLayout(const Look &look) {
    resetLayout();
    Theme &theme = config.theme;
    theme.style = static_cast<int32_t>(look.style);
    theme.rowStyle = static_cast<int32_t>(look.rowStyle);
    theme.scale = look.scale;
    theme.rows = look.rows;
    theme.row = look.row;
    theme.radius = look.radius;
    theme.showsHeader = look.showsHeader;
    theme.moves = look.moves;
}

void useColors(const Look &look) {
    resetColorsAndFonts();
    Theme &theme = config.theme;
    theme.titleFont = static_cast<int32_t>(look.titleFont);
    theme.barOpacity = look.barOpacity;
    theme.backgroundOpacity = look.backgroundOpacity;
}

/* The menu stays on its side of the screen. */
void use(const Look &look) {
    const Theme before = config.theme;
    useLayout(look);
    useColors(look);
    config.theme.anchor = before.anchor;
    config.theme.offsetX = before.offsetX;
    config.theme.offsetY = before.offsetY;
    config.theme.accent = accentNamed(look.accent);
    stopLiveTheme();
}

template <int32_t index> constexpr Item rowOf() {
    return Action(looks[index].name, [] { use(looks[index]); }).icon(icons::brush).about(looks[index].about);
}

constexpr Item items[] = {rowOf<0>(), rowOf<1>(), rowOf<2>(), rowOf<3>(),
                          rowOf<4>(), rowOf<5>(), rowOf<6>()};
static_assert(count(items) == count(looks), "one row for each look");

/* The themes before the menu was called Vexx, in their order. Two of them have a new one in their place. */
constexpr const char *formerAccents[] = {
    "XyraL",      "XyraL Blue", "Coral Bay",  "Ocean",    "Crimson",     "Lime",     "Amber", "Violet",
    "Flamingo",   "Lagoon",     "Graphite",   "Midnight", "Mint",        "Copper",   "Rose",  "Sand",
    "Neon Night", "Toxic",      "Blood Moon", "Iced Out", "Deep Freeze", "Vaporwave",
};

/* What the player had goes to My looks, so that nobody loses it. */
void keepFormerLook() {
    constexpr int32_t beforeVexx = 1;
    if (seenVersion == beforeVexx) {
        const int32_t accent = clamp(config.theme.accent, 0, count(formerAccents) - 1);
        config.theme.accent = accentNamed(formerAccents[accent]);
        keepLook(myLooks - 1);
    }
}

void init() {
    if (seenVersion < newest) {
        keepFormerLook();
        use(looks[0]);
        seenVersion = newest;
    }
}

constexpr Setting settings[] = {
    {"look_version", seenVersion, versions},
};

} // namespace

void resetLookLayout() {
    useLayout(looks[0]);
}

void resetLookColors() {
    useColors(looks[0]);
}

const Page menuLooksPage = {.title = "Menu Looks", .items = items};

const Feature looksFeature = {.settings = settings, .init = init};
