#include "misc/photo.hpp"
#include "vehicle/vehicle.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

bool showsTag;
bool tagHasTime;
bool tagHasSpeed;
int32_t tagCorner;
const char *const tagCornerNames[] = {"Top right", "Top left", "Top middle", "Bottom middle", nullptr};

namespace {

char ownText[48]; /* of the player, or empty */

constexpr TextBox boxes[] = {
    {.x = 2740.0F, .y = 40.0F, .width = 1040.0F, .height = 70.0F, .align = Align::Right},
    {.x = 60.0F, .y = 40.0F, .width = 1040.0F, .height = 70.0F, .align = Align::Left},
    {.x = 1400.0F, .y = 40.0F, .width = 1040.0F, .height = 70.0F, .align = Align::Center},
    {.x = 1400.0F, .y = 2060.0F, .width = 1040.0F, .height = 70.0F, .align = Align::Center},
};
static_assert(count(boxes) == count(tagCornerNames) - 1, "every corner needs a name");

void frame() {
    constexpr uint32_t gray = 0xC8D2DC;
    /* The menu is on the right side at first, so the tag would be on top of it. */
    if (!showsTag || photoMode || isMenuOpen()) {
        return;
    }
    char text[48];
    TextWriter out(text);
    if (tagHasTime && areKnown(needs<World::timeNeeds>)) {
        const TimeOfDay now = World::time();
        out.append("   ", now.hour, now.minute < 10 ? ":0" : ":", now.minute);
    }
    if (tagHasSpeed && areKnown(needs<natives::entityVelocity>)) {
        if (const Vehicle vehicle = Player::current().vehicle()) {
            out.append("   ", static_cast<int32_t>(vehicle.speed() * kmh), " km/h");
        }
    }
    const TextSpan spans[] = {
        {.text = ownText[0] != '\0' ? ownText : "VEXX",
         .size = 40,
         .color = colorOf(config.theme, ColoredPart::HeadingText),
         .font = TextFont::Bold},
        {.text = text, .size = 32, .color = gray},
    };
    showOverlayText(boxes[tagCorner], spans);
}

constexpr Setting settings[] = {
    {"xyral_tag", showsTag, false},   {"tag_text", ownText},
    {"tag_corner", tagCorner, tagCornerNames, 0}, {"tag_time", tagHasTime, true},
    {"tag_speed", tagHasSpeed, true},
};

} // namespace

void typeTagText() {
    typeText("Name tag", ownText, [](const char *text) {
        TextWriter(ownText).append(text);
        showsTag = true;
    });
}

const Feature tagFeature = {.settings = settings, .frame = frame};
