#include "misc/colours.hpp"

#include "common/picture_change.hpp"

using namespace ol;

namespace {

using lookRanges::percent;

int32_t look;

/* How much there is of each, 1 for as it is. */
struct Colours {
    float red = 1.0F;
    float green = 1.0F;
    float blue = 1.0F;
    float saturation = 1.0F;

    friend constexpr bool operator==(const Colours &, const Colours &) = default;
};

constexpr const char *lookNames[] = {
    "Off", "Black and white", "Sepia", "Golden", "Cold", "Faded", "Vivid", "Neon", "Toxic", nullptr,
};
constexpr Colours looks[] = {
    {},
    {.saturation = 0.0F},
    {.red = 1.15F, .green = 0.95F, .blue = 0.65F, .saturation = 0.0F},
    {.red = 1.15F, .green = 1.0F, .blue = 0.75F, .saturation = 1.1F},
    {.red = 0.8F, .green = 0.95F, .blue = 1.2F, .saturation = 0.9F},
    {.saturation = 0.45F},
    {.saturation = 1.5F},
    {.red = 1.2F, .green = 0.85F, .blue = 1.25F, .saturation = 1.5F},
    {.red = 0.8F, .green = 1.2F, .blue = 0.65F, .saturation = 0.8F},
};
static_assert(count(lookNames) == count(looks) + 1, "one name for each look");

/* Only the screen for calibrating the TV needs this one. The game keeps writing to some of the others. */
BorrowedChange change(0x4d613fa2, 7);

constexpr auto colourNeeds = listOf<borrowedChangeNeeds, menu::values::pictureColors>;

PictureChange::Number numberAt(int32_t place, float value) {
    return {
        .id = static_cast<uint32_t>(menu::values::pictureColors.get() + place),
        .value = value,
        .unknown = place == 0 ? 1.0F : 0.0F,
    };
}

void show(const Colours &colours) {
    const PictureChange::Number isUsed = numberAt(0, 1.0F);
    change.show({
        isUsed,
        numberAt(0x8, colours.red),
        numberAt(0x9, colours.green),
        numberAt(0xa, colours.blue),
        /* This is left to its own slider unless a look changes it. */
        colours.saturation == 1.0F ? isUsed : numberAt(0x13, colours.saturation),
    });
}

/* So much of a slider, and of what the row does to it. */
float shownPart(int32_t slider, float ofRow) {
    const float whole = static_cast<float>(slider) / 100.0F * ofRow;
    const float shown = static_cast<float>(picture::shownStrength()) / 100.0F;
    return 1.0F + ((whole - 1.0F) * shown);
}

void frame() {
    if (!areKnown(needs<colourNeeds>)) {
        return;
    }
    const Colours &row = looks[look];
    const Colours wanted = {
        .red = shownPart(picture::look.red, row.red),
        .green = shownPart(picture::look.green, row.green),
        .blue = shownPart(picture::look.blue, row.blue),
        .saturation = shownPart(picture::look.colour, row.saturation),
    };
    if (wanted != Colours{}) {
        show(wanted);
    } else {
        change.hide(numberAt(0, 0.0F));
    }
}

void reset() {
    look = 0;
    picture::look.red = picture::look.green = picture::look.blue = picture::look.colour = percent.initial;
}

constexpr Setting settings[] = {
    {"colour_look", look, lookNames, 0},
    {"colour_red", picture::look.red, percent},
    {"colour_green", picture::look.green, percent},
    {"colour_blue", picture::look.blue, percent},
    {"colour_strength", picture::look.colour, percent},
};

constexpr Item items[] = {
    Action("Reset colours", reset),
    Choice("Look", look, lookNames).needs(needs<colourNeeds>).about("The rows below change it further"),
    Number("Red", picture::look.red, percent, "%").needs(needs<colourNeeds>),
    Number("Green", picture::look.green, percent, "%").needs(needs<colourNeeds>),
    Number("Blue", picture::look.blue, percent, "%").needs(needs<colourNeeds>),
    Number("All colours", picture::look.colour, percent, "%")
        .needs(needs<colourNeeds>)
        .about("How strong they are; 0 is black and white"),
};

} // namespace

FilmLook withColourRow(FilmLook sliders) {
    const auto add = [](int32_t &slider, float ofRow) {
        const float both = static_cast<float>(slider) * ofRow;
        slider = clamp(static_cast<int32_t>(both + 0.5F), percent.min, percent.max);
    };
    const Colours &row = looks[look];
    add(sliders.red, row.red);
    add(sliders.green, row.green);
    add(sliders.blue, row.blue);
    add(sliders.colour, row.saturation);
    return sliders;
}

void turnOffColourRow() {
    look = 0;
}

const Feature coloursFeature = {.settings = settings, .init = [] { change.reset(); }, .frame = frame};

const Page coloursPage = {.title = "Colours", .items = items};
