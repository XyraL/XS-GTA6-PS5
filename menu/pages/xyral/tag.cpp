#include "misc/photo.hpp"
#include "vehicle/vehicle.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

bool showsTag;

namespace {

void frame() {
    constexpr TextBox box = {.x = 2740.0F, .y = 40.0F, .width = 1040.0F, .height = 70.0F, .align = Align::Right};
    constexpr uint32_t white = 0xFFFFFF;
    constexpr uint32_t pink = 0xFF5FB4;
    constexpr uint32_t gray = 0xC8D2DC;
    /* The menu is on the right side at first, so the tag would be on top of it. */
    if (!showsTag || photoMode || isMenuOpen()) {
        return;
    }
    char text[48];
    TextWriter out(text);
    if (areKnown(needs<World::timeNeeds>)) {
        const TimeOfDay now = World::time();
        out.append("   ", now.hour, now.minute < 10 ? ":0" : ":", now.minute);
    }
    if (const Vehicle vehicle = Player::current().vehicle(); vehicle && areKnown(needs<natives::entityVelocity>)) {
        out.append("   ", static_cast<int32_t>(vehicle.speed() * kmh), " km/h");
    }
    const TextSpan spans[] = {
        {.text = "XyraL", .size = 38, .color = white, .font = TextFont::Bold},
        {.text = "Scripts", .size = 38, .color = pink, .font = TextFont::Bold},
        {.text = text, .size = 32, .color = gray},
    };
    showOverlayText(box, spans);
}

constexpr Setting settings[] = {
    {"xyral_tag", showsTag, false},
};

} // namespace

const Feature tagFeature = {.settings = settings, .frame = frame};
