#include "core/html.hpp"
#include "core/keyboard.hpp"
#include "core/play.hpp"
#include "ol/angle.hpp"
#include "ol/gfx.hpp"
#include "ol/log.hpp"

namespace ol {

namespace {

constexpr uint32_t white = 0xFFFFFF;
constexpr uint32_t quietColor = 0xAFAFAF;

/* Sizes in stage units, at the normal size of the menu. */
constexpr float keyWidth = 136.0F;
constexpr float keyHeight = 92.0F;
constexpr float keyGap = 10.0F;
constexpr float padding = 30.0F;
constexpr float titleHeight = 80.0F;
constexpr float fieldHeight = 100.0F;
constexpr float fieldGap = 22.0F; /* above and below it */
constexpr float hintsHeight = 78.0F;
constexpr float lowest = 2040.0F; /* of the stage, where every TV still shows it */
constexpr float innerWidth = (static_cast<float>(keyColumns) * (keyWidth + keyGap)) - keyGap;
constexpr float keysHeight = (static_cast<float>(keyRows) * (keyHeight + keyGap)) - keyGap;

/* What stands on a wide key, and the button that does the same from anywhere. */
struct WideLabel {
    const char *text;
    gfx::ButtonPicture picture;
    const char *button; /* its name, for a game without the pictures */
};

struct KeyboardHint {
    gfx::ButtonPicture picture;
    const char *button;
    const char *action;
};

constexpr KeyboardHint hints[] = {
    {.picture = gfx::ButtonPicture::Cross, .button = "Cross", .action = "Type"},
    {.picture = gfx::ButtonPicture::Circle, .button = "Circle", .action = "Cancel"},
    {.picture = gfx::ButtonPicture::L1, .button = "L1", .action = ""},
    {.picture = gfx::ButtonPicture::R1, .button = "R1", .action = "Move in the text"},
};

/* Beside the symbols, it tells what comes next. */
const char *shiftLabel(const KeyboardView &view) {
    if (!view.symbols) {
        return view.shift == Shift::On ? "CAPS" : "Shift";
    }
    switch (view.shift) {
    case Shift::Once:
        return "\u00c1 \u00d6 \u00d1";
    case Shift::On:
        return "! ? @";
    default:
        return "\u00e1 \u00f6 \u20ac";
    }
}

WideLabel labelOf(WideKey key, const KeyboardView &view) {
    switch (key) {
    case WideKey::Shift:
        return {.text = shiftLabel(view), .picture = gfx::ButtonPicture::L2, .button = "L2"};
    case WideKey::Symbols:
        return {.text = view.symbols ? "abc" : "#+=", .picture = gfx::ButtonPicture::L3, .button = "L3"};
    case WideKey::Space:
        return {.text = "Space", .picture = gfx::ButtonPicture::Triangle, .button = "Triangle"};
    case WideKey::Delete:
        return {.text = "Delete", .picture = gfx::ButtonPicture::Square, .button = "Square"};
    default:
        return {.text = "Done", .picture = gfx::ButtonPicture::R2, .button = "R2"};
    }
}

/* Whether it does something to the keys that are typed next. */
bool isOn(WideKey key, const KeyboardView &view) {
    return (key == WideKey::Shift && view.shift != Shift::Off) || (key == WideKey::Symbols && view.symbols);
}

/* Where everything is, in the size of the menu. */
class Layout {
  public:
    explicit Layout(const Theme &theme)
        : scale_(static_cast<float>(theme.scale) / static_cast<float>(layout::scale.initial)),
          radius_(scaled(static_cast<float>(theme.radius) * 1.15F)) {
        const float width = scaled(innerWidth + (2.0F * padding));
        const float height = scaled(titleHeight + (2.0F * fieldGap) + fieldHeight + keysHeight + hintsHeight);
        frame_ = {.x = (stageWidth - width) * 0.5F, .y = lowest - height, .width = width, .height = height};
    }

    [[nodiscard]] float scaled(float size) const { return size * scale_; }
    [[nodiscard]] int32_t font(float size) const { return static_cast<int32_t>(scaled(size)); }
    [[nodiscard]] float radius() const { return radius_; }
    [[nodiscard]] float keyRadius() const { return clamp(radius_ * 0.8F, 0.0F, scaled(keyHeight) * 0.5F); }

    [[nodiscard]] const Box &frame() const { return frame_; }
    [[nodiscard]] Box title() const { return inside(0.0F, titleHeight); }
    [[nodiscard]] Box field() const { return inside(titleHeight + fieldGap, fieldHeight); }
    [[nodiscard]] Box hints() const { return inside(keysTop + keysHeight, hintsHeight); }

    [[nodiscard]] Box key(int32_t row, int32_t column) const {
        const float step = keyWidth + keyGap;
        Box box = inside(keysTop + (static_cast<float>(row) * (keyHeight + keyGap)), keyHeight);
        box.x += scaled(static_cast<float>(column) * step);
        box.width = scaled(keyWidth);
        return box;
    }

    [[nodiscard]] Box wideKey(int32_t index) const {
        Box box = key(letterRows, index * columnsOfWideKey);
        box.width = scaled((static_cast<float>(columnsOfWideKey) * (keyWidth + keyGap)) - keyGap);
        return box;
    }

  private:
    static constexpr float keysTop = titleHeight + (2.0F * fieldGap) + fieldHeight;

    /* A part of the frame, from side to side. */
    [[nodiscard]] Box inside(float from, float height) const {
        return {.x = frame_.x + scaled(padding),
                .y = frame_.y + scaled(from),
                .width = scaled(innerWidth),
                .height = scaled(height)};
    }

    float scale_;
    float radius_;
    Box frame_;
};

struct LabelObjects {
    gfx::ButtonIcon icon;
    gfx::Text text;
};

/* The game destroys them together with the movie. */
class KeyboardObjects {
  public:
    /* Makes them when the keyboard is shown for the first time. */
    bool prepare() {
        constexpr int32_t mostTries = 3;
        if (!isReady_ && tries_ < mostTries) {
            const int32_t tries = tries_ + 1;
            isReady_ = build();
            if (!isReady_) {
                log("[ol] gfx keyboard failed");
                forget();
            }
            tries_ = tries;
        }
        return isReady_;
    }

    void forget() { __builtin_memset(static_cast<void *>(this), 0, sizeof *this); }

    void hide() const {
        if (isReady_) {
            layer_.setVisible(false);
        }
    }

    void update(const KeyboardView &view, const Theme &theme);

  private:
    bool build() {
        if (!root_.openRoot() || !layer_.create("flash.display.Sprite") || !root_.addChild(layer_) ||
            !sheet_.create(layer_) || !gradient_.create() || !shadow_.create() || !title_.create(layer_, shadow_) ||
            !count_.create(layer_, shadow_) || !typed_.create(layer_, shadow_)) {
            return false;
        }
        for (gfx::Text &key : keys_) {
            if (!key.create(layer_, shadow_)) {
                return false;
            }
        }
        for (LabelObjects &label : wide_) {
            if (!label.text.create(layer_, shadow_)) {
                return false;
            }
        }
        for (LabelObjects &hint : hints_) {
            if (!hint.text.create(layer_, shadow_)) {
                return false;
            }
        }
        return true;
    }

    void useColors(const Theme &theme, ColoredPart left, ColoredPart right, double alpha) const {
        gradient_.setColors({.left = colorOf(theme, left), .right = colorOf(theme, right)}, alpha);
    }

    void drawFrame(const Layout &layout, const Theme &theme) const;
    void drawKey(const Box &box, float radius, bool isChosen, bool isLit, const Theme &theme) const;
    void updateText(const Layout &layout, const KeyboardView &view, const Theme &theme) const;
    void updateKeys(const Layout &layout, const KeyboardView &view, const Theme &theme);
    void updateHints(const Layout &layout, const Theme &theme);
    float placeLabel(LabelObjects &objects, const WideLabel &label, const Box &from, int32_t size, uint32_t color,
                     TextFont font) const;

    gfx::Object root_;
    gfx::Object layer_;
    gfx::Shape sheet_; /* behind the texts */
    gfx::Gradient gradient_;
    gfx::TextShadow shadow_;
    gfx::Text title_;
    gfx::Text count_;
    gfx::Text typed_;
    gfx::Text keys_[letterRows * keyColumns];
    LabelObjects wide_[wideKeys];
    LabelObjects hints_[count(hints)];
    bool isReady_ = false;
    int32_t tries_ = 0;
};

/* A dark sheet with a soft shadow, and light around it in the colors of the title bar. */
void KeyboardObjects::drawFrame(const Layout &layout, const Theme &theme) const {
    constexpr double shadows[] = {0.10, 0.14, 0.18, 0.22};
    constexpr double glow[] = {0.05, 0.07, 0.10};
    constexpr double sheetAlpha = 0.90; /* what is typed is read against a bright sky too */
    const Box &frame = layout.frame();
    for (int32_t i = 0; i < count(shadows); i++) {
        const float grow = layout.scaled(8.0F * static_cast<float>(count(shadows) - i));
        sheet_.drawRound(frame.grown(grow).moved(0.0F, layout.scaled(4.0F)), layout.radius() + grow, 0, shadows[i]);
    }
    gradient_.place(frame, pi * 0.25F);
    for (int32_t i = 0; i < count(glow); i++) {
        const float grow = layout.scaled(6.0F * static_cast<float>(count(glow) - i));
        useColors(theme, ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight, glow[i]);
        sheet_.drawRound(frame.grown(grow), layout.radius() + grow, gradient_);
    }
    const float line = layout.scaled(2.8F);
    useColors(theme, ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight, 0.95);
    sheet_.drawRound(frame.grown(line), layout.radius() + line, gradient_);
    sheet_.drawRound(frame, layout.radius(), 0); /* the light does not shine through the sheet */
    sheet_.drawRound(frame, layout.radius(), colorOf(theme, ColoredPart::Background), sheetAlpha);

    const Box field = layout.field();
    gradient_.place(field);
    useColors(theme, ColoredPart::ControlsLeft, ColoredPart::ControlsRight, 0.9);
    sheet_.drawRound(field.grown(line), layout.keyRadius() + line, gradient_);
    sheet_.drawRound(field, layout.keyRadius(), 0x0B0B0E);
}

void KeyboardObjects::drawKey(const Box &box, float radius, bool isChosen, bool isLit, const Theme &theme) const {
    constexpr double usual = 0.09;
    constexpr double glow = 0.25;
    if (!isChosen) {
        sheet_.drawRound(box, radius, white, usual);
    }
    if (isChosen) {
        const float grow = box.height * 0.07F;
        gradient_.place(box);
        useColors(theme, ColoredPart::SelectionLeft, ColoredPart::SelectionRight, glow);
        sheet_.drawRound(box.grown(grow), radius + grow, gradient_);
        useColors(theme, ColoredPart::SelectionLeft, ColoredPart::SelectionRight, 1.0);
        sheet_.drawRound(box, radius, gradient_);
    }
    if (isLit) { /* a line along the bottom */
        const float thickness = box.height * 0.08F;
        const Box line = {.x = box.x + radius,
                          .y = box.bottom() - (thickness * 2.0F),
                          .width = box.width - (2.0F * radius),
                          .height = thickness};
        sheet_.drawRound(line, thickness * 0.5F, isChosen ? white : colorOf(theme, ColoredPart::ControlsLeft));
    }
}

/* The title, what was typed with the caret in it, and how much still fits. */
void KeyboardObjects::updateText(const Layout &layout, const KeyboardView &view, const Theme &theme) const {
    constexpr uint32_t dimCaret = 0x4A4A52;
    const auto titleFont = static_cast<TextFont>(theme.titleFont);
    const int32_t titleSize = layout.font(46.0F);
    title_.write(
        {.text = view.title, .size = titleSize, .color = colorOf(theme, ColoredPart::TitleText), .font = titleFont},
        Align::Left, textLine(layout.title(), titleSize));

    char number[24];
    TextWriter(number).append(view.letters, " / ", longestTyped);
    const int32_t numberSize = layout.font(34.0F);
    count_.write({.text = number,
                  .size = numberSize,
                  .color = view.letters < longestTyped ? quietColor : colorOf(theme, ColoredPart::ValueText),
                  .font = titleFont},
                 Align::Right, textLine(layout.title(), numberSize));

    char before[sizeof view.text];
    copyText(before, sizeof before, view.text, static_cast<size_t>(view.caret));
    Box field = layout.field();
    field.x += layout.scaled(28.0F);
    field.width -= layout.scaled(56.0F);
    const auto place = [&](int32_t size) {
        const uint32_t color = colorOf(theme, ColoredPart::RowText);
        const uint32_t caret = view.caretShines ? colorOf(theme, ColoredPart::ControlsLeft) : dimCaret;
        constexpr auto font = TextFont::Regular;
        const TextSpan spans[] = {
            {.text = before, .size = size, .color = color, .font = font},
            {.text = "|", .size = size, .color = caret, .font = font},
            {.text = &view.text[view.caret], .size = size, .color = color, .font = font},
        };
        char html[htmlCapacity * 2];
        TextWriter out(html);
        writeHtmlLine(out, Align::Left, spans);
        Box box = textLine(field, size);
        box.width = stageWidth; /* so that nothing is cut off before it is measured */
        typed_.place(html, box);
    };
    const int32_t size = layout.font(54.0F);
    place(size);
    if (const float width = typed_.textWidth(); width > field.width) {
        place(static_cast<int32_t>(static_cast<float>(size) * field.width / width));
    }
}

/* A picture of a button and a text, from the left. Returns how wide they are together. */
float KeyboardObjects::placeLabel(LabelObjects &objects, const WideLabel &label, const Box &from, int32_t size,
                                  uint32_t color, TextFont font) const {
    const float side = static_cast<float>(size) * 1.35F;
    const float gap = static_cast<float>(size) * 0.35F;
    const Box icon = {.x = from.x, .y = from.y + ((from.height - side) * 0.5F), .width = side, .height = side};
    const bool hasIcon = objects.icon.show(layer_, label.picture, icon);
    const TextSpan spans[] = {
        {.text = hasIcon ? "" : label.button, .size = size, .color = quietColor, .font = font},
        {.text = hasIcon ? "" : "  ", .size = size, .color = quietColor, .font = font},
        {.text = label.text, .size = size, .color = color, .font = font},
    };
    char html[htmlCapacity];
    TextWriter out(html);
    writeHtmlLine(out, Align::Left, spans);
    const float start = hasIcon ? side + (label.text[0] != '\0' ? gap : 0.0F) : 0.0F;
    Box box = textLine(from.moved(start, 0.0F), size);
    box.width = stageWidth;
    objects.text.place(html, box);
    return start + objects.text.textWidth();
}

void KeyboardObjects::updateKeys(const Layout &layout, const KeyboardView &view, const Theme &theme) {
    const int32_t size = layout.font(46.0F);
    const uint32_t color = colorOf(theme, ColoredPart::RowText);
    const auto font = static_cast<TextFont>(theme.rowFont);
    for (int32_t row = 0; row < letterRows; row++) {
        for (int32_t column = 0; column < keyColumns; column++) {
            const Box box = layout.key(row, column);
            drawKey(box, layout.keyRadius(), row == view.row && column == view.column, false, theme);
            keys_[(row * keyColumns) + column].write(
                {.text = letterAt(view, row, column), .size = size, .color = color, .font = TextFont::Regular},
                Align::Center, textLine(box, size));
        }
    }
    const int32_t wideSize = layout.font(38.0F);
    for (int32_t i = 0; i < wideKeys; i++) {
        const auto key = static_cast<WideKey>(i);
        const Box box = layout.wideKey(i);
        drawKey(box, layout.keyRadius(), view.row == letterRows && view.column / columnsOfWideKey == i, isOn(key, view),
                theme);
        /* The first time finds out how wide it is. */
        const WideLabel label = labelOf(key, view);
        const float width = placeLabel(wide_[i], label, box, wideSize, color, font);
        placeLabel(wide_[i], label, box.moved((box.width - width) * 0.5F, 0.0F), wideSize, color, font);
    }
}

void KeyboardObjects::updateHints(const Layout &layout, const Theme &theme) {
    constexpr uint32_t actionColor = 0xD2D2D2;
    const int32_t size = layout.font(32.0F);
    const auto font = static_cast<TextFont>(theme.rowFont);
    const auto placeAll = [&](float x) {
        const float start = x;
        for (int32_t i = 0; i < count(hints); i++) {
            const auto &[picture, button, action] = hints[i];
            Box box = layout.hints();
            box.x = x;
            x += placeLabel(hints_[i], {.text = action, .picture = picture, .button = button}, box, size, actionColor,
                            font);
            x += layout.scaled(action[0] != '\0' ? 46.0F : 12.0F);
        }
        return x - start - layout.scaled(46.0F);
    };
    const Box &line = layout.hints();
    placeAll(line.x + ((line.width - placeAll(line.x)) * 0.5F));
}

/* All of it on every render, or the engine does not show it. */
void KeyboardObjects::update(const KeyboardView &view, const Theme &theme) {
    const Layout layout(theme);
    sheet_.clear();
    drawFrame(layout, theme);
    updateText(layout, view, theme);
    updateKeys(layout, view, theme);
    updateHints(layout, theme);
    layer_.setVisible(true);
}

/* Render-thread state. */
KeyboardObjects objects;

} // namespace

void renderKeyboard(const KeyboardView &view, const Theme &theme) {
    if (!view.open || isGamePaused() || !objects.prepare()) {
        objects.hide();
    } else {
        objects.update(view, theme);
    }
}

void forgetKeyboardObjects() {
    objects.forget();
}

} // namespace ol
