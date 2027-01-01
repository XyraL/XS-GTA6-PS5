#include "ol/angle.hpp"
#include "ol/gfx.hpp"
#include "scripts/script.hpp"

/*
 * Pictures that a script puts together out of panels, texts and buttons: ui.box() and so on. A script says what is in
 * a picture and then calls ui.show(), and it stays until the next one. The game's render thread draws it.
 */

using namespace ol;

namespace scripts {

namespace {

constexpr uint32_t white = 0xFFFFFF;

/* Scripts count 1920 by 1080, and the stage has twice as much. */
constexpr float uiWidth = stageWidth / 2.0F;
constexpr float uiHeight = stageHeight / 2.0F;
constexpr float toStage = 2.0F;

constexpr int32_t layers = 2; /* all shapes of a layer are behind its texts */
constexpr int32_t mostDrawings = 240;
constexpr int32_t mostLetters = 4096; /* of all texts of a picture */
constexpr int32_t mostCorners = 480;
constexpr int32_t mostPictures = 3; /* scripts that show one at the same time */

/* --- What is in a picture --------------------------------------------------------------------------- */

enum class Kind : uint8_t { Box, Fade, Circle, Ring, Polygon, Digits, Text, Paragraph, Button };

struct Drawing {
    Kind kind = Kind::Box;
    uint8_t layer = 0;
    uint8_t font = 0;
    uint8_t align = 0;
    uint16_t start = 0; /* of its letters or corners */
    uint16_t size = 0;
    ::ol::Box box;      /* on the stage */
    float round = 0.0F; /* the radius of its corners, or the inner one of a ring */
    float from = 0.0F;  /* the angles of a ring, or how far a gradient is turned */
    float to = 0.0F;
    float alpha = 1.0F;
    uint32_t color = white;
    uint32_t second = white;
};

struct Picture {
    FixedList<Drawing, mostDrawings> drawings;
    FixedList<gfx::Corner, mostCorners> corners;
    char letters[mostLetters] = {};
    int32_t letterCount = 0;
    int32_t layer = 0;

    void clear() {
        drawings.clear();
        corners.clear();
        letterCount = 0;
        layer = 0;
    }

    [[nodiscard]] const char *textOf(const Drawing &drawing) const { return letters + drawing.start; }
    [[nodiscard]] List<const gfx::Corner> cornersOf(const Drawing &drawing) const {
        return {corners.begin() + drawing.start, drawing.size};
    }
};

/* From the script thread to the render thread. The number is odd while it is being written. */
struct Shown {
    const Script *owner = nullptr; /* nullptr for a free one; only the script thread uses it */
    uint32_t sequence = 0;
    Picture picture;
};

Shown shown[mostPictures];
uint32_t rendersSinceFrame; /* the game may stop the scripts and still draw */
bool isHidden;              /* while the menu is open */

void publish(Shown &place, const Picture &picture) {
    __atomic_fetch_add(&place.sequence, 1U, __ATOMIC_ACQ_REL);
    __builtin_memcpy(static_cast<void *>(&place.picture), &picture, sizeof picture);
    __atomic_fetch_add(&place.sequence, 1U, __ATOMIC_RELEASE);
}

/* --- What scripts call ------------------------------------------------------------------------------ */

constexpr char pictureName[] = "ui picture";

/* The one that the script is working on, in its own memory. */
Picture &pictureOf(lua_State *state) {
    lua_getfield(state, LUA_REGISTRYINDEX, pictureName);
    auto *picture = static_cast<Picture *>(lua_touserdata(state, -1));
    lua_pop(state, 1);
    if (!picture) {
        picture = static_cast<Picture *>(lua_newuserdatauv(state, sizeof(Picture), 0));
        __builtin_memset(static_cast<void *>(picture), 0, sizeof *picture);
        lua_setfield(state, LUA_REGISTRYINDEX, pictureName);
    }
    return *picture;
}

float checkUnit(lua_State *state, int index) {
    constexpr float farthest = 4000.0F;
    return checkNumber(state, index, -farthest, farthest) * toStage;
}

float unitOr(lua_State *state, int index, float value) {
    constexpr float farthest = 4000.0F;
    return numberOr(state, index, value, 0.0F, farthest) * toStage;
}

float alphaAt(lua_State *state, int index) {
    return numberOr(state, index, 1.0F, 0.0F, 1.0F);
}

/* x, y, width, height */
Box checkBox(lua_State *state, int index) {
    const Box box = {
        .x = checkUnit(state, index),
        .y = checkUnit(state, index + 1),
        .width = checkUnit(state, index + 2),
        .height = checkUnit(state, index + 3),
    };
    return {.x = box.x,
            .y = box.y,
            .width = box.width > 0.0F ? box.width : 0.0F,
            .height = box.height > 0.0F ? box.height : 0.0F};
}

int add(lua_State *state, Drawing drawing) {
    Picture &picture = pictureOf(state);
    drawing.layer = static_cast<uint8_t>(picture.layer);
    if (!picture.drawings.add(drawing)) {
        return luaL_error(state, "a picture can have %d things in it", int{mostDrawings});
    }
    return 0;
}

void addLetters(lua_State *state, Drawing &drawing, const char *text) {
    Picture &picture = pictureOf(state);
    const auto size = static_cast<int32_t>(textLength(text));
    if (picture.letterCount + size + 1 > mostLetters) {
        luaL_error(state, "the texts of a picture can have %d letters", int{mostLetters});
        return;
    }
    drawing.start = static_cast<uint16_t>(picture.letterCount);
    drawing.size = static_cast<uint16_t>(size);
    __builtin_memcpy(picture.letters + picture.letterCount, text, static_cast<size_t>(size) + 1);
    picture.letterCount += size + 1;
}

/* x, y, width, height, colour, how solid it is, the radius of its corners */
int addBox(lua_State *state) {
    return add(state, {.kind = Kind::Box,
                       .box = checkBox(state, 1),
                       .round = unitOr(state, 7, 0.0F),
                       .alpha = alphaAt(state, 6),
                       .color = colorOr(state, 5, 0)});
}

/* The same from one colour to another: x, y, width, height, first, second, how solid, radius, angle */
int addFade(lua_State *state) {
    constexpr float most = 360.0F;
    return add(state, {.kind = Kind::Fade,
                       .box = checkBox(state, 1),
                       .round = unitOr(state, 8, 0.0F),
                       .from = numberOr(state, 9, 0.0F, -most, most) * degree,
                       .alpha = alphaAt(state, 7),
                       .color = colorOr(state, 5, 0),
                       .second = colorOr(state, 6, white)});
}

Box around(float x, float y, float radius) {
    return Box{.x = x, .y = y}.grown(radius);
}

/* x, y, radius, colour, how solid */
int addCircle(lua_State *state) {
    return add(state, {.kind = Kind::Circle,
                       .box = around(checkUnit(state, 1), checkUnit(state, 2), unitOr(state, 3, 0.0F)),
                       .alpha = alphaAt(state, 5),
                       .color = colorOr(state, 4, white)});
}

/* x, y, inner and outer radius, from and to in degrees clockwise from the top, colour, how solid */
int addRing(lua_State *state) {
    constexpr float most = 720.0F;
    const float from = checkNumber(state, 5, -most, most);
    const float to = checkNumber(state, 6, -most, most);
    if (to <= from) {
        return 0;
    }
    return add(state, {.kind = Kind::Ring,
                       .box = {.x = checkUnit(state, 1), .y = checkUnit(state, 2), .width = unitOr(state, 4, 0.0F)},
                       .round = unitOr(state, 3, 0.0F),
                       .from = from * degree,
                       .to = to * degree,
                       .alpha = alphaAt(state, 8),
                       .color = colorOr(state, 7, white)});
}

/* colour, how solid, then x and y of each corner */
int addPolygon(lua_State *state) {
    constexpr int before = 2;
    constexpr int least = 3;
    constexpr int most = 32;
    const int corners = (lua_gettop(state) - before) / 2;
    luaL_argcheck(state, corners >= least && corners <= most, before + 1, "a shape has 3 to 32 corners");
    Picture &picture = pictureOf(state);
    if (picture.corners.size() + corners > mostCorners) {
        return luaL_error(state, "the shapes of a picture can have %d corners", int{mostCorners});
    }
    Drawing drawing = {.kind = Kind::Polygon,
                       .start = static_cast<uint16_t>(picture.corners.size()),
                       .size = static_cast<uint16_t>(corners),
                       .alpha = alphaAt(state, 2),
                       .color = colorOr(state, 1, white)};
    for (int i = 0; i < corners; i++) {
        const int place = before + 1 + (2 * i);
        picture.corners.add({.x = checkUnit(state, place), .y = checkUnit(state, place + 1)});
    }
    return add(state, drawing);
}

/* Like on a clock or a radar: text, x, y, height, colour, how solid the parts are that do not shine */
int addDigits(lua_State *state) {
    constexpr float faint = 0.1F;
    Drawing drawing = {.kind = Kind::Digits,
                       .box = {.x = checkUnit(state, 2), .y = checkUnit(state, 3), .height = unitOr(state, 4, 40.0F)},
                       .alpha = numberOr(state, 6, faint, 0.0F, 1.0F),
                       .color = colorOr(state, 5, white)};
    addLetters(state, drawing, luaL_checkstring(state, 1));
    return add(state, drawing);
}

constexpr const char *alignNames[] = {"left", "center", "right", nullptr};
constexpr const char *uiFontNames[] = {"condensed", "regular", "bold",     "sans",        "sansbold",
                                       "book",      "machine", "headline", "handwriting", nullptr};
constexpr float smallest = 8.0F;
constexpr float largest = 200.0F;
constexpr float usualSize = 24.0F;

/* text, x, y, size, colour, "left", "center" or "right", font, the most width, which makes it smaller */
int addText(lua_State *state) {
    const char *const text = luaL_checkstring(state, 1);
    const float size = numberOr(state, 4, usualSize, smallest, largest) * toStage;
    Drawing drawing = {
        .kind = Kind::Text,
        .font = static_cast<uint8_t>(checkName(state, 7, uiFontNames, "condensed")),
        .align = static_cast<uint8_t>(checkName(state, 6, alignNames, "left")),
        .box = {.x = checkUnit(state, 2), .y = checkUnit(state, 3), .width = unitOr(state, 8, 0.0F), .height = size},
        .color = colorOr(state, 5, white),
    };
    if (*text == '\0') {
        return 0;
    }
    addLetters(state, drawing, text);
    return add(state, drawing);
}

/* On as many lines as it needs: text, x, y, width, height, size, colour, font */
int addParagraph(lua_State *state) {
    const char *const text = luaL_checkstring(state, 1);
    Drawing drawing = {
        .kind = Kind::Paragraph,
        .font = static_cast<uint8_t>(checkName(state, 8, uiFontNames, "condensed")),
        .box = checkBox(state, 2),
        .round = numberOr(state, 6, usualSize, smallest, largest) * toStage,
        .color = colorOr(state, 7, white),
    };
    if (*text == '\0') {
        return 0;
    }
    addLetters(state, drawing, text);
    return add(state, drawing);
}

constexpr const char *pictureNames[] = {
    "up",     "down",   "left",     "right", "leftright", "updown", "l3", "r3",    "cross",
    "circle", "square", "triangle", "l1",    "l2",        "r1",     "r2", nullptr,
};

constexpr gfx::ButtonPicture buttonPictures[] = {
    gfx::ButtonPicture::PadUp,    gfx::ButtonPicture::PadDown,      gfx::ButtonPicture::PadLeft,
    gfx::ButtonPicture::PadRight, gfx::ButtonPicture::PadLeftRight, gfx::ButtonPicture::PadUpDown,
    gfx::ButtonPicture::L3,       gfx::ButtonPicture::R3,           gfx::ButtonPicture::Cross,
    gfx::ButtonPicture::Circle,   gfx::ButtonPicture::Square,       gfx::ButtonPicture::Triangle,
    gfx::ButtonPicture::L1,       gfx::ButtonPicture::L2,           gfx::ButtonPicture::R1,
    gfx::ButtonPicture::R2,
};
static_assert(count(pictureNames) == count(buttonPictures) + 1, "one for each name");

/* The picture of a button, with its middle there: name, x, y, size */
int addButton(lua_State *state) {
    constexpr float usual = 36.0F;
    constexpr float half = 0.5F;
    const auto button = static_cast<uint8_t>(buttonPictures[checkName(state, 1, pictureNames)]);
    const float size = unitOr(state, 4, usual);
    return add(
        state,
        {.kind = Kind::Button, .font = button, .box = around(checkUnit(state, 2), checkUnit(state, 3), size * half)});
}

/* What comes next lies in front of all that was there before, or behind it. */
int chooseLayer(lua_State *state) {
    constexpr const char *layerNames[] = {"back", "front", nullptr};
    pictureOf(state).layer = checkName(state, 1, layerNames);
    return 0;
}

int startPicture(lua_State *state) {
    pictureOf(state).clear();
    return 0;
}

Shown *placeFor(const Script &script) {
    Shown *free = nullptr;
    for (Shown &place : shown) {
        if (place.owner == &script) {
            return &place;
        }
        free = !free && !place.owner ? &place : free;
    }
    return free;
}

/* From now on, until the next one. Returns false when too many scripts show one. */
int showPicture(lua_State *state) {
    Picture &picture = pictureOf(state);
    const Script &script = scriptOf(state);
    Shown *const place = placeFor(script);
    if (place) {
        place->owner = &script;
        publish(*place, picture);
    }
    picture.clear();
    lua_pushboolean(state, place ? 1 : 0);
    return 1;
}

int hidePicture(lua_State *state) {
    removePicture(scriptOf(state));
    return 0;
}

constexpr luaL_Reg functions[] = {
    {"start", gameFunction<startPicture>},     {"box", gameFunction<addBox>},
    {"fade", gameFunction<addFade>},           {"circle", gameFunction<addCircle>},
    {"ring", gameFunction<addRing>},           {"shape", gameFunction<addPolygon>},
    {"digits", gameFunction<addDigits>},       {"text", gameFunction<addText>},
    {"paragraph", gameFunction<addParagraph>}, {"button", gameFunction<addButton>},
    {"layer", gameFunction<chooseLayer>},      {"show", gameFunction<showPicture>},
    {"hide", gameFunction<hidePicture>},       {nullptr, nullptr},
};

/* --- On the render thread --------------------------------------------------------------------------- */

/* The seven parts of a digit, from the top one clockwise, and then the one in the middle. */
struct Glyph {
    char letter;
    uint8_t parts;
};

constexpr Glyph glyphs[] = {
    {'0', 0x3F}, {'1', 0x06}, {'2', 0x5B}, {'3', 0x4F}, {'4', 0x66}, {'5', 0x6D}, {'6', 0x7D},
    {'7', 0x07}, {'8', 0x7F}, {'9', 0x6F}, {'-', 0x40}, {'A', 0x77}, {'C', 0x39}, {'E', 0x79},
    {'F', 0x71}, {'H', 0x76}, {'L', 0x38}, {'O', 0x3F}, {'P', 0x73}, {'S', 0x6D}, {'U', 0x3E},
    {'b', 0x7C}, {'c', 0x58}, {'d', 0x5E}, {'n', 0x54}, {'o', 0x5C}, {'r', 0x50}, {'t', 0x78},
};

constexpr int32_t partCount = 7;

uint8_t partsOf(char letter) {
    for (const Glyph &glyph : glyphs) {
        if (glyph.letter == letter) {
            return glyph.parts;
        }
    }
    return 0;
}

/* Leans a little to the right. */
class DigitPainter {
  public:
    DigitPainter(const gfx::Shape &sheet, const Drawing &drawing)
        : sheet_(sheet), left_(drawing.box.x), top_(drawing.box.y), height_(drawing.box.height) {}

    void draw(const char *text, bool isLit) {
        constexpr float step = 0.74F; /* of the height, from one digit to the next */
        constexpr float dotStep = 0.24F;
        x_ = left_;
        for (; *text != '\0'; text++) {
            const bool isDot = *text == '.' || *text == ':';
            if (isDot) {
                drawDots(*text == ':', isLit);
            } else {
                const uint8_t parts = partsOf(*text);
                for (int32_t part = 0; part < partCount; part++) {
                    if (((parts >> static_cast<uint32_t>(part)) & 1U) == (isLit ? 1U : 0U)) {
                        drawPart(part);
                    }
                }
            }
            x_ += height_ * (isDot ? dotStep : step);
        }
    }

  private:
    static constexpr float width = 0.52F; /* of the height */
    static constexpr float half = 0.055F; /* of how thick a part is */
    static constexpr float gap = 0.018F;
    static constexpr float lean = 0.10F;

    [[nodiscard]] gfx::Corner at(float x, float y) const {
        return {.x = x_ + ((x + (lean * (1.0F - y))) * height_), .y = top_ + (y * height_)};
    }

    void drawPart(int32_t part) const {
        constexpr float middle = 0.5F;
        constexpr float low = 1.0F - half;
        constexpr float right = width - half;
        struct Line {
            float x;
            float y;
            float toX;
            float toY;
        };
        constexpr Line lines[partCount] = {
            {half, half, right, half},     {right, half, right, middle}, {right, middle, right, low},
            {half, low, right, low},       {half, middle, half, low},    {half, half, half, middle},
            {half, middle, right, middle},
        };
        const Line &line = lines[part];
        if (line.y == line.toY) {
            const float from = line.x + gap;
            const float to = line.toX - gap;
            const gfx::Corner corners[] = {
                at(from, line.y), at(from + half, line.y - half), at(to - half, line.y - half),
                at(to, line.y),   at(to - half, line.y + half),   at(from + half, line.y + half)};
            sheet_.addPolygon(corners);
            return;
        }
        const float from = line.y + gap;
        const float to = line.toY - gap;
        const gfx::Corner corners[] = {
            at(line.x, from), at(line.x + half, from + half), at(line.x + half, to - half),
            at(line.x, to),   at(line.x - half, to - half),   at(line.x - half, from + half)};
        sheet_.addPolygon(corners);
    }

    void drawDots(bool areTwo, bool isLit) const {
        constexpr float size = 0.06F;
        constexpr float upper = 0.3F;
        constexpr float lower = 0.7F;
        if (!isLit) {
            return;
        }
        const auto drawDot = [this](float y) {
            const gfx::Corner corners[] = {at(0.0F, y - size), at(size * 2.0F, y - size), at(size * 2.0F, y + size),
                                           at(0.0F, y + size)};
            sheet_.addPolygon(corners);
        };
        drawDot(areTwo ? upper : 1.0F - size);
        if (areTwo) {
            drawDot(lower);
        }
    }

    const gfx::Shape &sheet_;
    float left_;
    float top_;
    float height_;
    float x_ = 0.0F;
};

/* One layer. Texts and buttons are made when they are needed for the first time. The game destroys all of them
 * together with the movie. */
class LayerObjects {
  public:
    bool create(const gfx::Object &root) {
        return layer_.create("flash.display.Sprite") && root.addChild(layer_) && sheet_.create(layer_) &&
               shadow_.create();
    }

    void begin() {
        sheet_.clear();
        usedTexts_ = 0;
        usedButtons_ = 0;
        usedFades_ = 0;
        layer_.setVisible(true);
    }

    void draw(const Picture &picture, const Drawing &drawing) {
        const auto alpha = static_cast<double>(drawing.alpha);
        switch (drawing.kind) {
        case Kind::Box:
            sheet_.drawRound(drawing.box, drawing.round, drawing.color, alpha);
            break;
        case Kind::Fade:
            drawFade(drawing, alpha);
            break;
        case Kind::Circle:
            sheet_.drawEllipse(drawing.box, drawing.color, alpha);
            break;
        case Kind::Ring:
            sheet_.drawRingPart({.x = drawing.box.x,
                                 .y = drawing.box.y,
                                 .inner = drawing.round,
                                 .outer = drawing.box.width,
                                 .from = drawing.from,
                                 .to = drawing.to},
                                drawing.color, alpha);
            break;
        case Kind::Polygon:
            sheet_.drawPolygon(picture.cornersOf(drawing), drawing.color, alpha);
            break;
        case Kind::Digits:
            drawDigits(drawing, picture.textOf(drawing), alpha);
            break;
        case Kind::Text:
        case Kind::Paragraph:
            drawText(drawing, picture.textOf(drawing));
            break;
        case Kind::Button:
            drawButton(drawing);
            break;
        }
    }

    /* What is left from the picture before. */
    void end() const {
        for (int32_t i = usedTexts_; i < madeTexts_; i++) {
            texts_[i].setVisible(false);
        }
        for (int32_t i = usedButtons_; i < mostButtons; i++) {
            buttons_[i].hide();
        }
    }

    void hide() const { layer_.setVisible(false); }

  private:
    static constexpr int32_t mostTexts = 72;
    static constexpr int32_t mostButtons = 12;
    static constexpr int32_t mostFades = 24;

    /* Each needs its own, as the engine draws them later. */
    void drawFade(const Drawing &drawing, double alpha) {
        if (usedFades_ >= mostFades) {
            sheet_.drawRound(drawing.box, drawing.round, drawing.color, alpha);
            return;
        }
        if (usedFades_ >= madeFades_) {
            if (!fades_[madeFades_].create()) {
                return;
            }
            madeFades_++;
        }
        const gfx::Gradient &fade = fades_[usedFades_++];
        fade.setColors({.left = drawing.color, .right = drawing.second}, alpha);
        fade.place(drawing.box, drawing.from);
        sheet_.drawRound(drawing.box, drawing.round, fade);
    }

    void drawDigits(const Drawing &drawing, const char *text, double alpha) const {
        DigitPainter painter(sheet_, drawing);
        if (alpha > 0.0) {
            sheet_.beginPolygons(drawing.color, alpha);
            painter.draw(text, false);
            sheet_.endPolygons();
        }
        sheet_.beginPolygons(drawing.color);
        painter.draw(text, true);
        sheet_.endPolygons();
    }

    void drawText(const Drawing &drawing, const char *text) {
        if (usedTexts_ >= mostTexts) {
            return;
        }
        if (usedTexts_ >= madeTexts_) {
            if (!texts_[madeTexts_].create(layer_, shadow_)) {
                return;
            }
            madeTexts_++;
        }
        const gfx::Text &field = texts_[usedTexts_++];
        const bool isParagraph = drawing.kind == Kind::Paragraph;
        TextSpan span = {
            .text = text,
            .size = static_cast<int32_t>(isParagraph ? drawing.round : drawing.box.height),
            .color = drawing.color,
            .font = static_cast<TextFont>(drawing.font),
        };
        field.set("multiline", isParagraph);
        field.set("wordWrap", isParagraph);
        if (isParagraph) {
            field.write(span, Align::Left, drawing.box);
            return;
        }
        const auto align = static_cast<Align>(drawing.align);
        const Box line = lineFor(drawing.box, align);
        field.write(span, align, line);
        if (drawing.box.width <= 0.0F) {
            return;
        }
        if (const float width = field.textWidth(); width > drawing.box.width) {
            const int32_t before = span.size;
            span.size = static_cast<int32_t>(static_cast<float>(span.size) * drawing.box.width / width);
            constexpr float half = 0.5F;
            const float lower = static_cast<float>(before - span.size) * lineHeight * half;
            field.write(span, align, line.moved(0.0F, lower));
        }
    }

    static constexpr float lineHeight = 1.45F; /* of the size of the letters */

    /* As wide as the screen, or the engine would cut it off. */
    static Box lineFor(const Box &text, Align align) {
        constexpr float half = 0.5F;
        const float left = align == Align::Left     ? text.x
                           : align == Align::Center ? text.x - (stageWidth * half)
                                                    : text.x - stageWidth;
        return {.x = left, .y = text.y, .width = stageWidth, .height = text.height * lineHeight};
    }

    void drawButton(const Drawing &drawing) {
        if (usedButtons_ < mostButtons) {
            buttons_[usedButtons_++].show(layer_, static_cast<gfx::ButtonPicture>(drawing.font), drawing.box);
        }
    }

    gfx::Object layer_;
    gfx::Shape sheet_;
    gfx::TextShadow shadow_;
    gfx::Gradient fades_[mostFades];
    gfx::Text texts_[mostTexts];
    gfx::ButtonIcon buttons_[mostButtons];
    int32_t madeFades_ = 0;
    int32_t madeTexts_ = 0;
    int32_t usedFades_ = 0;
    int32_t usedTexts_ = 0;
    int32_t usedButtons_ = 0;
};

class Screen {
  public:
    void render() {
        constexpr uint32_t mostRenders = 20; /* without a frame, as in a cutscene or while the game loads */
        const bool isStopped = __atomic_add_fetch(&rendersSinceFrame, 1U, __ATOMIC_ACQ_REL) > mostRenders;
        const bool wanted = copyPictures() && !isStopped && !__atomic_load_n(&isHidden, __ATOMIC_ACQUIRE);
        if (!wanted) {
            hide();
            return;
        }
        if (!prepare()) {
            return;
        }
        for (int32_t i = 0; i < layers; i++) {
            layers_[i].begin();
            for (const Picture &picture : pictures_) {
                for (const Drawing &drawing : picture.drawings) {
                    if (drawing.layer == i) {
                        layers_[i].draw(picture, drawing);
                    }
                }
            }
            layers_[i].end();
        }
        isShown_ = true;
    }

    void forget() { __builtin_memset(static_cast<void *>(this), 0, sizeof *this); }

  private:
    /* Returns whether there is something to show. */
    bool copyPictures() {
        bool any = false;
        for (int32_t i = 0; i < mostPictures; i++) {
            const Shown &from = shown[i];
            const uint32_t before = __atomic_load_n(&from.sequence, __ATOMIC_ACQUIRE);
            const bool isNew = before != copied_[i] || !hasCopied_;
            if (isNew && (before & 1U) == 0) {
                __builtin_memcpy(static_cast<void *>(&next_), &from.picture, sizeof next_);
                __atomic_thread_fence(__ATOMIC_ACQUIRE);
                if (__atomic_load_n(&from.sequence, __ATOMIC_ACQUIRE) == before) {
                    __builtin_memcpy(static_cast<void *>(&pictures_[i]), &next_, sizeof next_);
                    copied_[i] = before;
                }
            }
            any = any || !pictures_[i].drawings.isEmpty();
        }
        hasCopied_ = true;
        return any;
    }

    /* Makes the layers when something is shown for the first time. */
    bool prepare() {
        constexpr int32_t mostTries = 3;
        if (isReady_ || tries_ >= mostTries) {
            return isReady_;
        }
        tries_++;
        isReady_ = root_.openRoot();
        for (LayerObjects &layer : layers_) {
            isReady_ = isReady_ && layer.create(root_);
        }
        if (!isReady_) {
            log("[scripts] the pictures of scripts cannot be shown");
        }
        return isReady_;
    }

    void hide() {
        if (isShown_) {
            for (const LayerObjects &layer : layers_) {
                layer.hide();
            }
        }
        isShown_ = false;
    }

    Picture pictures_[mostPictures];
    Picture next_;
    uint32_t copied_[mostPictures] = {};
    gfx::Object root_;
    LayerObjects layers_[layers];
    int32_t tries_ = 0;
    bool hasCopied_ = false;
    bool isReady_ = false;
    bool isShown_ = false;
};

constinit Screen screen;

} // namespace

void addPictures(lua_State *state) {
    addTable(state, "ui", functions);
    lua_getglobal(state, "ui");
    lua_pushinteger(state, static_cast<lua_Integer>(uiWidth));
    lua_setfield(state, -2, "width");
    lua_pushinteger(state, static_cast<lua_Integer>(uiHeight));
    lua_setfield(state, -2, "height");
    lua_pop(state, 1);
}

void updatePictures() {
    __atomic_store_n(&rendersSinceFrame, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&isHidden, isMenuOpen(), __ATOMIC_RELEASE);
}

void removePicture(const Script &script) {
    static const Picture nothing;
    for (Shown &place : shown) {
        if (place.owner == &script) {
            publish(place, nothing);
            place.owner = nullptr;
        }
    }
}

void renderPictures() {
    screen.render();
}

void forgetPictures() {
    screen.forget();
}

} // namespace scripts
