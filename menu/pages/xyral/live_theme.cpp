#include "common/rainbow.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

int32_t liveTheme;

/* The first is not "Off", as that would make it a mod, which "Disable all mods" changes. */
const char *const liveThemeNames[] = {"Still", "Vice sunset", "RGB", "Pulse", "Police", "Shine", nullptr};

namespace {

enum class Live : int32_t { Still, Wave, Rgb, Pulse, Police, Shine };

/* The bars and controls, each with a left and a right end. They are the first ones of ColoredPart. */
constexpr int32_t ends = static_cast<int32_t>(ColoredPart::ControlsRight) + 1;

/* What the user had before, then whether that is in use. It is saved because the menu saves its colors when it closes,
 * and those are the moving ones. */
uint32_t kept[ends + 1];

uint32_t mix(uint32_t from, uint32_t to, float part) {
    uint32_t color = 0;
    for (uint32_t shift = 0; shift <= 16; shift += 8) {
        const auto a = static_cast<float>((from >> shift) & 0xFFU);
        const auto b = static_cast<float>((to >> shift) & 0xFFU);
        color |= static_cast<uint32_t>(a + ((b - a) * part) + 0.5F) << shift;
    }
    return color;
}

/* Goes from 0 to 1 and back. */
float swing(uint32_t frames, uint32_t behind) {
    const uint32_t place = (frameNumber() + behind) % (2 * frames);
    const float way = static_cast<float>(place) / static_cast<float>(frames);
    return way > 1.0F ? 2.0F - way : way;
}

uint32_t rainbowColor() {
    constexpr uint32_t partFrames = 60;
    uint32_t color = 0;
    for (uint32_t part = 0; part < 3; part++) {
        color = (color << 8U) | static_cast<uint32_t>(rainbow(part, partFrames) * 255.0F);
    }
    return color;
}

/* The colors of the two ends of a bar. */
struct Bar {
    uint32_t left;
    uint32_t right;
};

Bar barNow() {
    constexpr uint32_t orange = 0xFF8A4C;
    constexpr uint32_t violet = 0x7A2BD6;
    constexpr uint32_t pink = 0xFF3D9A;
    constexpr uint32_t dark = 0x0A0A14;
    constexpr uint32_t red = 0xFF1428;
    constexpr uint32_t blue = 0x1446FF;
    constexpr uint32_t white = 0xFFFFFF;
    constexpr float dimmest = 0.35F;
    const Accent &accent = accents[config.theme.accent];
    switch (static_cast<Live>(liveTheme)) {
    case Live::Wave:
        return {.left = mix(pink, orange, swing(75, 0)), .right = mix(violet, pink, swing(75, 40))};
    case Live::Rgb: {
        const uint32_t color = rainbowColor();
        return {.left = color, .right = mix(color, dark, 0.6F)};
    }
    case Live::Pulse: {
        const float light = dimmest + ((1.0F - dimmest) * swing(30, 0));
        return {.left = mix(dark, accent.left, light), .right = mix(dark, accent.right, light)};
    }
    case Live::Police: {
        const float side = swing(12, 0);
        return {.left = mix(red, dark, side), .right = mix(dark, blue, side)};
    }
    case Live::Shine: { /* a glint that runs over the bar, and then a pause */
        constexpr uint32_t frames = 26;
        constexpr uint32_t pause = 130;
        const uint32_t place = frameNumber() % (pause + (3 * frames));
        const auto glint = [place](uint32_t from) {
            constexpr float brightest = 0.75F;
            if (place < from || place >= from + (2 * frames)) {
                return 0.0F;
            }
            const float way = static_cast<float>(place - from) / static_cast<float>(frames);
            return brightest * (way > 1.0F ? 2.0F - way : way);
        };
        return {.left = mix(accent.left, white, glint(0)), .right = mix(accent.right, white, glint(frames))};
    }
    default:
        return {.left = accent.left, .right = accent.right};
    }
}

bool isKept() {
    return kept[ends] != 0;
}

void giveBack() {
    if (isKept()) {
        for (int32_t i = 0; i < ends; i++) {
            config.theme.colors[i] = kept[i];
        }
        kept[ends] = 0;
    }
}

void frame() {
    if (static_cast<Live>(liveTheme) == Live::Still) {
        giveBack();
        return;
    }
    if (!isMenuOpen()) {
        return;
    }
    if (!isKept()) {
        for (int32_t i = 0; i < ends; i++) {
            kept[i] = config.theme.colors[i];
        }
        kept[ends] = 1;
    }
    const Bar bar = barNow();
    for (int32_t i = 0; i < ends; i += 2) {
        config.theme.colors[i] = bar.left;
        config.theme.colors[i + 1] = bar.right;
    }
}

constexpr Setting settings[] = {
    {"live_theme", liveTheme, liveThemeNames, 0},
    {"live_theme_kept", kept},
};

} // namespace

uint32_t colorBehindLiveTheme(int32_t part) {
    return isKept() && part < ends ? kept[part] : config.theme.colors[part];
}

void stopLiveTheme() {
    liveTheme = 0;
    kept[ends] = 0;
}

const Feature liveThemeFeature = {.settings = settings, .frame = frame};
