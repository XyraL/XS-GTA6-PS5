#include "common/screen_box.hpp"
#include "ol/box.hpp"
#include "pcmods/mod.hpp"

/* What ViceHook has for the screen: boxes, lines and text for one frame, and messages. Places are from 0 to 1, and
 * colors are 0xRRGGBBAA. */

using namespace ol;

namespace pcMods {

namespace {

constexpr int32_t yes = 1;
constexpr int32_t no = 0;

uint32_t colorOf(uint32_t rgba) {
    constexpr uint32_t alphaBits = 8;
    return rgba >> alphaBits;
}

int32_t alphaOf(uint32_t rgba) {
    constexpr uint32_t all = 0xff;
    return static_cast<int32_t>(rgba & all);
}

/* --- Boxes and lines ----------------------------------------------------------------------------------- */

/* The game has room for some hundred of them in each frame. */
bool hasRoom() {
    constexpr int32_t mostShapes = 300;
    static uint32_t frame;
    static int32_t used;
    if (frame != frameNumber()) {
        frame = frameNumber();
        used = 0;
    }
    return used++ < mostShapes;
}

void OL_PC drawRect(float x, float y, float width, float height, uint32_t rgba) {
    if (alphaOf(rgba) == 0 || !(width > 0.0F) || !(height > 0.0F) || !hasRoom()) {
        return;
    }
    const ScreenBox box = {.left = x, .top = y, .right = x + width, .bottom = y + height};
    onGameStack([&] { fillBox(box, colorOf(rgba), alphaOf(rgba)); });
}

/* The middle color, as the game's boxes have only one. */
void OL_PC drawGradient(float x, float y, float width, float height, uint32_t from, uint32_t to, int32_t /*across*/,
                        float /*radius*/, float /*line*/) {
    constexpr uint32_t lowBits = 0xfefefefe;
    constexpr uint32_t lastBits = 0x01010101;
    drawRect(x, y, width, height, ((from & lowBits) >> 1U) + ((to & lowBits) >> 1U) + (from & to & lastBits));
}

void OL_PC drawLineBetween(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    constexpr float thinnest = 2.0F;
    if (alphaOf(rgba) == 0 || !hasRoom()) {
        return;
    }
    const float line = width * stageHeight > thinnest ? width * stageHeight : thinnest;
    onGameStack([&] { drawLine({.x = x1, .y = y1}, {.x = x2, .y = y2}, colorOf(rgba), line); });
}

/* --- Text ------------------------------------------------------------------------------------------------- */

constexpr float lineHeight = 1.25F;

/* One line. `x` is where it starts, its middle or its end. */
bool showLine(const char *text, float x, float y, float size, uint32_t color, Align align) {
    constexpr float half = 0.5F;
    const float place = x * stageWidth;
    const float width = align == Align::Center ? 2.0F * (place < stageWidth * half ? place : stageWidth - place)
                        : align == Align::Left ? stageWidth - place
                                               : place;
    const TextBox box = {.x = align == Align::Center ? place - (width * half) : (align == Align::Left ? place : 0.0F),
                         .y = y * stageHeight,
                         .width = width,
                         .height = size * stageHeight * lineHeight,
                         .align = align};
    const TextSpan span = {.text = text, .size = static_cast<int32_t>(size * stageHeight), .color = color};
    return showOverlayText(box, {&span, 1});
}

void OL_PC drawTextFont(const char *text, float x, float y, float size, uint32_t rgba, int32_t align,
                        int32_t /*font*/) {
    static constexpr Align aligns[] = {Align::Left, Align::Center, Align::Right};
    constexpr float smallest = 0.008F;
    constexpr float largest = 0.2F;
    if (!text || alphaOf(rgba) == 0 || !(x >= 0.0F && x <= 1.0F) || !(y >= 0.0F && y <= 1.0F) || !(size > 0.0F)) {
        return;
    }
    size = clamp(size, smallest, largest);
    char line[160];
    while (*text != '\0') {
        size_t length = 0;
        while (text[length] != '\0' && text[length] != '\n') {
            length++;
        }
        copyText(line, sizeof line, text, length);
        onGameStack([&] { showLine(line, x, y, size, colorOf(rgba), aligns[align >= 0 && align < 3 ? align : 0]); });
        y += size * lineHeight;
        text += length + (text[length] != '\0' ? 1 : 0);
    }
}

void OL_PC drawText(const char *text, float x, float y, float size, uint32_t rgba, int32_t align) {
    drawTextFont(text, x, y, size, rgba, align, 0);
}

bool isIn(char letter, const char *all) {
    for (; *all != '\0'; all++) {
        if (*all == letter) {
            return true;
        }
    }
    return false;
}

/* About as wide as the game writes it, in parts of its size. */
float widthOf(char letter) {
    constexpr uint8_t inside = 0x80; /* the second half of a letter that has several bytes */
    constexpr uint8_t bits = 0xc0;
    if ((static_cast<uint8_t>(letter) & bits) == inside) {
        return 0.0F;
    }
    if (isIn(letter, " iljI.,:;'!|()[]")) {
        return 0.22F;
    }
    if (isIn(letter, "mwMW@%")) {
        return 0.62F;
    }
    return letter >= 'A' && letter <= 'Z' ? 0.46F : 0.40F;
}

float OL_PC getTextWidthFont(const char *text, float size, int32_t /*font*/) {
    float widest = 0.0F;
    float width = 0.0F;
    for (; text && *text != '\0'; text++) {
        width = *text == '\n' ? 0.0F : width + widthOf(*text);
        widest = width > widest ? width : widest;
    }
    return widest * size * stageHeight / stageWidth;
}

float OL_PC getTextWidth(const char *text, float size) {
    return getTextWidthFont(text, size, 0);
}

float OL_PC getTextHeight(const char *text, float size, int32_t /*font*/) {
    int32_t lines = text && *text != '\0' ? 1 : 0;
    for (; text && *text != '\0'; text++) {
        lines += *text == '\n' ? 1 : 0;
    }
    return static_cast<float>(lines) * size * lineHeight;
}

int32_t OL_PC worldToScreen(const Vec3 *place, float *x, float *y) {
    ScreenPoint point = {.x = -1.0F, .y = -1.0F};
    bool isSeen = false;
    if (place) {
        onGameStack([&] { isSeen = findPoint(*place, point); });
    }
    *x = isSeen ? point.x : -1.0F;
    *y = isSeen ? point.y : -1.0F;
    return isSeen ? yes : no;
}

/* --- Messages ------------------------------------------------------------------------------------------------- */

/* The objective and the subtitle, which stay for some time. */
struct Line {
    char text[160];
    int64_t until;
    int32_t owner;
};

enum LinePlace : uint8_t { Objective, Subtitle, LineCount };
Line lines[LineCount];

int32_t setLine(LinePlace place, const char *text, int32_t milliseconds) {
    constexpr int64_t forever = INT64_MAX;
    if (!text || *text == '\0' || milliseconds < 0) {
        return no;
    }
    copyText(lines[place].text, text);
    lines[place].until = milliseconds == 0 ? forever : now() + milliseconds;
    lines[place].owner = callingPcMod();
    return yes;
}

int32_t clearLine(LinePlace place) {
    const bool wasThere = lines[place].text[0] != '\0';
    lines[place] = {};
    return wasThere ? yes : no;
}

int32_t OL_PC hudObjective(const char *text, int32_t milliseconds) {
    return setLine(Objective, text, milliseconds);
}

int32_t OL_PC hudObjectiveClear() {
    return clearLine(Objective);
}

uint32_t OL_PC hudSubtitle(const char *text, int32_t milliseconds) {
    return milliseconds > 0 && setLine(Subtitle, text, milliseconds) == yes ? 1 : 0;
}

int32_t OL_PC hudSubtitleClear(uint32_t /*handle*/) {
    return clearLine(Subtitle);
}

void OL_PC showNotification(const char *text) {
    if (text && *text != '\0') {
        onGameStack([text] { showHelp(text); });
        say(text);
    }
}

int32_t OL_PC hudHint(const char *title, const char *body, float /*seconds*/) {
    char text[300];
    const bool hasTitle = title && *title != '\0';
    TextWriter(text).append(hasTitle ? title : "", hasTitle ? ": " : "", body ? body : "");
    showNotification(text);
    return yes;
}

int32_t OL_PC hudNotice(int32_t /*kind*/, const char *text, float /*seconds*/) {
    showNotification(text);
    return yes;
}

int32_t OL_PC hudTextCard(const char *sender, const char *text, uint64_t /*picture*/, float seconds,
                          int32_t /*layer*/) {
    return hudHint(sender, text, seconds);
}

} // namespace

void drawLines() {
    constexpr float middle = 0.5F;
    constexpr float size = 0.032F;
    constexpr uint32_t white = 0xFFFFFF;
    static constexpr float places[] = {0.90F, 0.84F};
    for (int32_t i = 0; i < count(lines); i++) {
        if (lines[i].until <= now()) {
            lines[i] = {};
        }
        if (lines[i].text[0] != '\0') {
            showLine(lines[i].text, middle, places[i], size, white, Align::Center);
        }
    }
}

void clearLines() {
    for (Line &line : lines) {
        line = {};
    }
}

Functions screenFunctions() {
    static const PcFunction all[] = {
        pcFunction("drawRect", drawRect),
        pcFunction("drawGradient", drawGradient),
        pcFunction("drawLine", drawLineBetween),
        pcFunction("drawText", drawText),
        pcFunction("drawTextFont", drawTextFont),
        pcFunction("getTextWidth", getTextWidth),
        pcFunction("getTextWidthFont", getTextWidthFont),
        pcFunction("getTextHeight", getTextHeight),
        pcFunction("worldToScreen", worldToScreen),
        pcFunction("showNotification", showNotification),
        pcFunction("hudObjective", hudObjective),
        pcFunction("hudObjectiveClear", hudObjectiveClear),
        pcFunction("hudSubtitle", hudSubtitle),
        pcFunction("hudSubtitleClear", hudSubtitleClear),
        pcFunction("hudHint", hudHint),
        pcFunction("hudNotice", hudNotice),
        pcFunction("hudTextCard", hudTextCard),
    };
    return all;
}

} // namespace pcMods
