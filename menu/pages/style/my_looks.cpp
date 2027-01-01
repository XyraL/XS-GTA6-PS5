#include "common/second_press.hpp"
#include "style/style.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

namespace {

/* --- What makes a look ----------------------------------------------------------------------- */

struct Field {
    int32_t Theme::*value;
    int32_t min;
    int32_t max;
};

constexpr Field between(int32_t Theme::*value, const IntRange &range) {
    return {.value = value, .min = range.min, .max = range.max};
}

/* One that is a place in a list, which ends with nullptr. */
constexpr Field listed(int32_t Theme::*value) {
    return {.value = value, .min = 0, .max = -1};
}

/* A saved look has them in this order, so new ones only go at the end. */
constexpr Field fields[] = {
    listed(&Theme::style),
    listed(&Theme::rowStyle),
    listed(&Theme::accent),
    listed(&Theme::picture),
    listed(&Theme::titleFont),
    listed(&Theme::rowFont),
    listed(&Theme::hints),
    between(&Theme::scale, layout::scale),
    between(&Theme::width, layout::width),
    between(&Theme::rows, layout::rows),
    between(&Theme::header, layout::header),
    between(&Theme::row, layout::row),
    between(&Theme::radius, layout::radius),
    between(&Theme::barOpacity, layout::barOpacity),
    between(&Theme::backgroundOpacity, layout::backgroundOpacity),
};
constexpr const char *const *fieldNames[] = {
    menuStyleNames, rowStyleNames, accentNames, headerNames, fontNames, fontNames, hintPlaceNames,
};

constexpr bool Theme::*switches[] = {
    &Theme::showsHeader,   &Theme::showsFooter,       &Theme::showsScrollbar, &Theme::showsIcons,
    &Theme::showsPictures, &Theme::showsExplanations, &Theme::moves,
};

int32_t sizeOf(const char *const *names) {
    int32_t size = 0;
    while (names[size]) {
        size++;
    }
    return size;
}

/* The file may have been changed by hand, or come from a menu with more themes. */
int32_t allowed(int32_t field, uint32_t number) {
    const int32_t max = field < count(fieldNames) ? sizeOf(fieldNames[field]) - 1 : fields[field].max;
    return clamp(static_cast<int32_t>(number), fields[field].min, max);
}

/* --- The places ------------------------------------------------------------------------------ */

/* First a 1, then the live theme, the switches, the colors and the fields. */
constexpr int32_t head = 3;
constexpr int32_t size = head + coloredPartCount + count(fields);
uint32_t numbers[myLooks * size];
SecondPress second;

uint32_t *lookAt(int32_t place) {
    return &numbers[place * size];
}

bool isKeptAt(int32_t place) {
    return lookAt(place)[0] == 1;
}

template <int32_t place> void keep() {
    if (isKeptAt(place) && !second.confirms("There is a look in this place. Press again to replace it.", place)) {
        return;
    }
    keepLook(place);
    showHelp("Your look is kept.");
}

template <int32_t place> void use() {
    if (!useKeptLook(place)) {
        showHelp("Keep a look in this place first.");
    }
}

template <int32_t place> void describe(TextWriter &out) {
    if (isKeptAt(place)) {
        out.append(accentNames[allowed(2, lookAt(place)[head + coloredPartCount + 2])]);
    } else {
        out.append("empty");
    }
}

constexpr Item items[] = {
    Section("My look 1"),
    Info("Kept", describe<0>),
    Action("Use look 1", use<0>).icon(icons::check),
    Action("Keep as look 1", keep<0>).icon(icons::heartPlain).about("Keeps how the menu looks now"),
    Section("My look 2"),
    Info("Kept", describe<1>),
    Action("Use look 2", use<1>).icon(icons::check),
    Action("Keep as look 2", keep<1>).icon(icons::heartPlain).about("Keeps how the menu looks now"),
    Section("My look 3"),
    Info("Kept", describe<2>),
    Action("Use look 3", use<2>).icon(icons::check),
    Action("Keep as look 3", keep<2>)
        .icon(icons::heartPlain)
        .about("Keeps how the menu looks now; after the update to Vexx this place has the look you had before"),
};

constexpr Setting settings[] = {
    {"my_looks", numbers},
};

} // namespace

void keepLook(int32_t place) {
    uint32_t *const look = lookAt(place);
    look[0] = 1;
    look[1] = static_cast<uint32_t>(liveTheme);
    look[2] = 0;
    for (int32_t i = 0; i < count(switches); i++) {
        look[2] |= (config.theme.*switches[i] ? 1U : 0U) << static_cast<uint32_t>(i);
    }
    for (int32_t i = 0; i < coloredPartCount; i++) {
        look[head + i] = colorBehindLiveTheme(i);
    }
    for (int32_t i = 0; i < count(fields); i++) {
        look[head + coloredPartCount + i] = static_cast<uint32_t>(config.theme.*fields[i].value);
    }
}

bool useKeptLook(int32_t place) {
    const uint32_t *const look = lookAt(place);
    if (!isKeptAt(place)) {
        return false;
    }
    stopLiveTheme();
    for (int32_t i = 0; i < count(switches); i++) {
        config.theme.*switches[i] = (look[2] >> static_cast<uint32_t>(i) & 1U) != 0;
    }
    for (int32_t i = 0; i < coloredPartCount; i++) {
        const uint32_t color = look[head + i];
        config.theme.colors[i] = color > 0xFFFFFFU ? noColor : color;
    }
    for (int32_t i = 0; i < count(fields); i++) {
        config.theme.*fields[i].value = allowed(i, look[head + coloredPartCount + i]);
    }
    liveTheme = clamp(static_cast<int32_t>(look[1]), 0, sizeOf(liveThemeNames) - 1);
    return true;
}

const Page myLooksPage = {.title = "My Looks", .items = items};
const Feature myLooksFeature = {.settings = settings};
