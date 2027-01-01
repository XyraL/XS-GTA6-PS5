#include "common/screen_box.hpp"
#include "ol/box.hpp"
#include "originals/originals.hpp"
#include "scripts/script.hpp"

/* What scripts can put on the screen for one frame, and the buttons of the controller. */

using namespace ol;

namespace scripts {

namespace {

constexpr uint32_t white = 0xFFFFFF;

/* --- draw ------------------------------------------------------------------------------------------- */

constexpr const char *alignNames[] = {"left", "center", "right", nullptr};

bool showText(const char *text, const ScreenPoint &place, int32_t size, uint32_t color, Align align) {
    constexpr float lineHeight = 1.5F;
    constexpr float half = 0.5F;
    const float x = place.x * stageWidth;
    const float width = align == Align::Center ? 2.0F * (x < stageWidth * half ? x : stageWidth - x)
                        : align == Align::Left ? stageWidth - x
                                               : x;
    const float left = align == Align::Center ? x - (width * half) : align == Align::Left ? x : 0.0F;
    const TextBox box = {
        .x = left,
        .y = place.y * stageHeight,
        .width = width,
        .height = static_cast<float>(size) * lineHeight,
        .align = align,
    };
    const TextSpan span = {.text = text, .size = size, .color = color};
    return showOverlayText(box, {&span, 1});
}

constexpr int32_t smallest = 20; /* letters, on a stage 2160 high */
constexpr int32_t largest = 300;
constexpr int32_t usualSize = 60;

/* text, x, y, size, colour, "left", "center" or "right" */
int drawText(lua_State *state) {
    const char *const text = luaL_checkstring(state, 1);
    const ScreenPoint place = {.x = checkNumber(state, 2, 0.0F, 1.0F), .y = checkNumber(state, 3, 0.0F, 1.0F)};
    const int32_t size = integerOr(state, 4, usualSize, smallest, largest);
    const uint32_t color = colorOr(state, 5, white);
    const auto align = static_cast<Align>(checkName(state, 6, alignNames, "left"));
    lua_pushboolean(state, showText(text, place, size, color, align) ? 1 : 0);
    return 1;
}

int drawTitle(lua_State *state) {
    const char *const big = luaL_checkstring(state, 1);
    originals::showLine(big, colorOr(state, 3, white), luaL_optstring(state, 2, ""));
    return 0;
}

/* A text at a place in the world. */
int drawLabel(lua_State *state) {
    const Vec3 place = checkPlace(state, 1);
    const char *const text = luaL_checkstring(state, 2);
    const uint32_t color = colorOr(state, 3, white);
    const int32_t size = integerOr(state, 4, usualSize, smallest, largest);
    ScreenPoint point;
    const bool isShown = findPoint(place, point) && showText(text, point, size, color, Align::Center);
    lua_pushboolean(state, isShown ? 1 : 0);
    return 1;
}

int drawDotAt(lua_State *state) {
    constexpr float usual = 24.0F;
    constexpr float most = 400.0F;
    const Vec3 place = checkPlace(state, 1);
    const uint32_t color = colorOr(state, 2, white);
    const float size = numberOr(state, 3, usual, 1.0F, most);
    ScreenPoint point;
    if (findPoint(place, point)) {
        drawDot(point, size, color);
    }
    return 0;
}

int drawLineBetween(lua_State *state) {
    const Vec3 from = checkPlace(state, 1);
    const Vec3 to = checkPlace(state, 2);
    const uint32_t color = colorOr(state, 3, white);
    ScreenPoint start;
    ScreenPoint end;
    if (findPoint(from, start) && findPoint(to, end)) {
        drawLine(start, end, color);
    }
    return 0;
}

/* A ring on the ground, such as a checkpoint: place, radius in metres, colour */
int drawRing(lua_State *state) {
    constexpr int32_t corners = 20;
    constexpr float mostRadius = 100.0F;
    const Vec3 middle = checkPlace(state, 1);
    const float radius = checkNumber(state, 2, 0.1F, mostRadius);
    const uint32_t color = colorOr(state, 3, white);
    ScreenPoint last;
    bool wasSeen = findPoint(middle + Vec3{.x = radius}, last);
    for (int32_t i = 1; i <= corners; i++) {
        const float angle = fullTurn * static_cast<float>(i) / static_cast<float>(corners);
        ScreenPoint next;
        const bool isSeen = findPoint(middle + Vec3{.x = cos(angle) * radius, .y = sin(angle) * radius}, next);
        if (wasSeen && isSeen) {
            drawLine(last, next, color, 6.0F);
        }
        last = next;
        wasSeen = isSeen;
    }
    return 0;
}

/* left, top, width, height, colour, how solid it is from 0 to 1 */
int drawBox(lua_State *state) {
    constexpr float solid = 255.0F;
    constexpr float usual = 0.7F;
    const float left = checkNumber(state, 1, 0.0F, 1.0F);
    const float top = checkNumber(state, 2, 0.0F, 1.0F);
    const float width = checkNumber(state, 3, 0.0F, 1.0F);
    const float height = checkNumber(state, 4, 0.0F, 1.0F);
    const uint32_t color = colorOr(state, 5, 0);
    const float alpha = numberOr(state, 6, usual, 0.0F, 1.0F);
    fillBox({.left = left, .top = top, .right = left + width, .bottom = top + height}, color,
            static_cast<int32_t>(alpha * solid));
    return 0;
}

constexpr luaL_Reg draw[] = {
    {"text", gameFunction<drawText>},
    {"title", gameFunction<drawTitle>},
    {"label", gameFunction<drawLabel>},
    {"dot", gameFunction<drawDotAt>},
    {"line", gameFunction<drawLineBetween>},
    {"ring", gameFunction<drawRing>},
    {"box", gameFunction<drawBox>},
    {nullptr, nullptr},
};

/* --- input ------------------------------------------------------------------------------------------ */

constexpr const char *buttonNames[] = {
    "cross", "circle", "square", "triangle", "l1",    "r1",      "l2",       "r2",    "l3",
    "r3",    "up",     "down",   "left",     "right", "options", "touchpad", nullptr,
};

constexpr uint32_t buttonBits[] = {
    buttons::cross, buttons::circle, buttons::square,  buttons::triangle, buttons::l1,       buttons::r1,
    buttons::l2,    buttons::r2,     buttons::l3,      buttons::r3,       buttons::padUp,    buttons::padDown,
    buttons::padLeft, buttons::padRight, buttons::options, buttons::touchpad,
};
static_assert(count(buttonNames) == count(buttonBits) + 1, "one for each name");

int isHeld(lua_State *state) {
    lua_pushboolean(state, padInput().isHeld(buttonBits[checkName(state, 1, buttonNames)]) ? 1 : 0);
    return 1;
}

int isPressed(lua_State *state) {
    lua_pushboolean(state, padInput().isPressed(buttonBits[checkName(state, 1, buttonNames)]) ? 1 : 0);
    return 1;
}

constexpr const char *stickNames[] = {"left", "right", nullptr};

/* From -1 to 1, to the right and up. */
int stick(lua_State *state) {
    constexpr float most = 128.0F;
    const Input &input = padInput();
    const Stick &wanted = checkName(state, 1, stickNames) == 0 ? input.leftStick : input.rightStick;
    lua_pushnumber(state, static_cast<float>(wanted.x) / most);
    lua_pushnumber(state, -static_cast<float>(wanted.y) / most);
    return 2;
}

int isMenuShown(lua_State *state) {
    lua_pushboolean(state, isMenuOpen() ? 1 : 0);
    return 1;
}

/* The game does not see these buttons in this frame. */
int hideButtons(lua_State *state) {
    uint32_t hidden = 0;
    for (int i = 1; i <= lua_gettop(state); i++) {
        hidden |= buttonBits[checkName(state, i, buttonNames)];
    }
    if (!isMenuOpen()) {
        hideFromGame(hidden);
    }
    return 0;
}

constexpr luaL_Reg input[] = {
    {"held", isHeld},          {"pressed", isPressed}, {"stick", stick},
    {"menuOpen", isMenuShown}, {"hide", hideButtons},  {nullptr, nullptr},
};

} // namespace

void addScreen(lua_State *state) {
    addTable(state, "draw", draw);
    addTable(state, "input", input);
}

} // namespace scripts
