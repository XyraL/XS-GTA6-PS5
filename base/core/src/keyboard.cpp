#include "core/keyboard.hpp"

#include "core/play.hpp"
#include "core/render.hpp"
#include "core/system_keyboard.hpp"
#include "ol/game.hpp"
#include "ol/text.hpp"
#include "ol/theme.hpp"

namespace ol {

namespace {

using KeyRow = const char *[keyColumns];

/* Shift gives what it gives on a keyboard of a computer. */
constexpr KeyRow letters[letterRows] = {
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
    {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"},
    {"a", "s", "d", "f", "g", "h", "j", "k", "l", "-"},
    {"z", "x", "c", "v", "b", "n", "m", ".", ":", "/"},
};
constexpr KeyRow capitals[letterRows] = {
    {"!", "@", "#", "$", "%", "^", "&", "*", "(", ")"},
    {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
    {"A", "S", "D", "F", "G", "H", "J", "K", "L", "_"},
    {"Z", "X", "C", "V", "B", "N", "M", ",", ";", "?"},
};
constexpr KeyRow symbols[letterRows] = {
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
    {"!", "?", ",", ";", "'", "\"", "(", ")", "[", "]"},
    {"@", "#", "$", "%", "^", "&", "*", "+", "=", "~"},
    {"_", "-", "`", "|", "\\", "/", "<", ">", "{", "}"},
};
constexpr KeyRow accented[letterRows] = {
    {"\u20ac", "\u00a3", "\u00a5", "\u00b0", "\u00a7", "\u00bf", "\u00a1", "\u00ab", "\u00bb", "\u00df"},
    {"\u00e1", "\u00e9", "\u00ed", "\u00f3", "\u00fa", "\u00e0", "\u00e8", "\u00ec", "\u00f2", "\u00f9"},
    {"\u00e4", "\u00eb", "\u00ef", "\u00f6", "\u00fc", "\u00e2", "\u00ea", "\u00ee", "\u00f4", "\u00fb"},
    {"\u00f1", "\u00e7", "\u00e5", "\u00f8", "\u00e6", "\u0153", "\u00e3", "\u00f5", "\u00fd", "\u00ff"},
};
constexpr KeyRow accentedCapitals[letterRows] = {
    {"\u20ac", "\u00a3", "\u00a5", "\u00b0", "\u00a7", "\u00bf", "\u00a1", "\u00ab", "\u00bb", "\u00df"},
    {"\u00c1", "\u00c9", "\u00cd", "\u00d3", "\u00da", "\u00c0", "\u00c8", "\u00cc", "\u00d2", "\u00d9"},
    {"\u00c4", "\u00cb", "\u00cf", "\u00d6", "\u00dc", "\u00c2", "\u00ca", "\u00ce", "\u00d4", "\u00db"},
    {"\u00d1", "\u00c7", "\u00c5", "\u00d8", "\u00c6", "\u0152", "\u00c3", "\u00d5", "\u00dd", "\u0178"},
};

constexpr uint32_t ways = buttons::padUp | buttons::padDown | buttons::padLeft | buttons::padRight;

enum class Ending : uint8_t { None, Confirmed, Cancelled };

/* Whether a byte of UTF-8 belongs to the letter that began before it. */
bool isInsideLetter(char byte) {
    return (static_cast<uint8_t>(byte) & 0xC0U) == 0x80;
}

/* Which way a stick is moved, as a button. A little less is enough to stay with the way it had. */
uint32_t wayOf(const Stick &stick, uint32_t before) {
    constexpr int32_t enough = 72;
    constexpr int32_t stays = 48;
    const auto isFar = [&](uint32_t way, int32_t far) { return far > ((before & way) != 0 ? stays : enough); };
    const int32_t right = stick.x;
    const int32_t down = stick.y;
    const bool isSideways = right * right > down * down;
    if (isSideways) {
        return isFar(buttons::padRight, right) ? buttons::padRight
                                               : (isFar(buttons::padLeft, -right) ? buttons::padLeft : 0);
    }
    return isFar(buttons::padDown, down) ? buttons::padDown : (isFar(buttons::padUp, -down) ? buttons::padUp : 0);
}

class Keyboard {
  public:
    void open(const char *title, const char *start) {
        view_ = {};
        view_.open = true;
        view_.row = 2; /* G is the nearest to all others */
        view_.column = 4;
        TextWriter(view_.title).append(title);
        while (*start != '\0' && view_.letters < longestTyped) {
            char letter[5] = {*start++};
            for (int32_t i = 1; i < count(letter) - 1 && isInsideLetter(*start); i++) {
                letter[i] = *start++;
            }
            insert(letter);
        }
        repeated_ = 0;
        stickWay_ = ways;
        unseen_ = 0;
        openedAt_ = tickNumber();
    }

    void close() { view_ = {}; }

    Ending update(const Input &controller) {
        constexpr int32_t mostUnseen = 60; /* without it, nobody knows why the controller does nothing */
        unseen_ = isInPlay() && isRenderReady() ? 0 : unseen_ + (isTick(1) ? 1 : 0);
        const Input input = withStick(controller);
        if (unseen_ > mostUnseen || input.isPressed(buttons::circle)) {
            return Ending::Cancelled;
        }
        useWays(input);
        const Ending ending = useButtons(input);
        constexpr uint32_t blink = 16;
        view_.caretShines = (tickNumber() - openedAt_) / blink % 2 == 0;
        return ending;
    }

    [[nodiscard]] const KeyboardView &view() const { return view_; }

  private:
    Input withStick(Input input) {
        const uint32_t way = wayOf(input.leftStick, stickWay_);
        input.held |= way;
        input.pressed |= way & ~stickWay_;
        stickWay_ = way;
        return input;
    }

    /* When the button goes down, and again and again while it stays down. */
    bool fires(const Input &input, uint32_t button) {
        constexpr int32_t delay = 12; /* ticks */
        constexpr int32_t rate = 3;
        if (input.isPressed(button)) {
            repeated_ = button;
            heldTicks_ = 0;
            return true;
        }
        if (repeated_ != button || !input.isHeld(button)) {
            repeated_ = repeated_ == button ? 0 : repeated_;
            return false;
        }
        if (!isTick(1)) {
            return false;
        }
        heldTicks_++;
        return heldTicks_ >= delay && (heldTicks_ - delay) % rate == 0;
    }

    void useWays(const Input &input) {
        const int32_t across = isOnWideKey() ? columnsOfWideKey : 1;
        const auto move = [](int32_t &place, int32_t step, int32_t size) { place = (place + step + size) % size; };
        if (fires(input, buttons::padUp)) {
            move(view_.row, -1, keyRows);
        } else if (fires(input, buttons::padDown)) {
            move(view_.row, 1, keyRows);
        } else if (fires(input, buttons::padLeft)) {
            move(view_.column, -across, keyColumns);
        } else if (fires(input, buttons::padRight)) {
            move(view_.column, across, keyColumns);
        }
    }

    /* The same ones as on the keyboard of the console. */
    Ending useButtons(const Input &input) {
        const bool deletes = isOnWideKey() && wideKey() == WideKey::Delete;
        if (fires(input, buttons::cross) && (deletes || input.isPressed(buttons::cross)) && press()) {
            return Ending::Confirmed;
        }
        if (fires(input, buttons::square)) {
            erase();
        }
        if (fires(input, buttons::l1)) {
            view_.caret = before(view_.caret);
        }
        if (fires(input, buttons::r1)) {
            view_.caret = after(view_.caret);
        }
        if (input.isPressed(buttons::triangle)) {
            insert(" ");
        }
        if (input.isPressed(buttons::l2)) {
            nextShift();
        }
        if (input.isPressed(buttons::l3)) {
            changeSymbols();
        }
        return input.isPressed(buttons::r2) ? Ending::Confirmed : Ending::None;
    }

    [[nodiscard]] bool isOnWideKey() const { return view_.row == letterRows; }
    [[nodiscard]] WideKey wideKey() const { return static_cast<WideKey>(view_.column / columnsOfWideKey); }

    /* Returns whether the text is done. */
    bool press() {
        if (!isOnWideKey()) {
            insert(letterAt(view_, view_.row, view_.column));
            view_.shift = view_.shift == Shift::Once && !view_.symbols ? Shift::Off : view_.shift;
            return false;
        }
        switch (wideKey()) {
        case WideKey::Shift:
            nextShift();
            break;
        case WideKey::Symbols:
            changeSymbols();
            break;
        case WideKey::Space:
            insert(" ");
            break;
        case WideKey::Delete:
            erase();
            break;
        case WideKey::Done:
            return true;
        }
        return false;
    }

    void nextShift() {
        view_.shift = view_.shift == Shift::Off ? Shift::Once : (view_.shift == Shift::Once ? Shift::On : Shift::Off);
    }

    void changeSymbols() {
        view_.symbols = !view_.symbols;
        view_.shift = Shift::Off;
    }

    [[nodiscard]] int32_t length() const { return static_cast<int32_t>(textLength(view_.text)); }

    /* The place one letter further to the left or to the right. */
    [[nodiscard]] int32_t before(int32_t place) const {
        do {
            place -= place > 0 ? 1 : 0;
        } while (isInsideLetter(view_.text[place]));
        return place;
    }

    [[nodiscard]] int32_t after(int32_t place) const {
        do {
            place += view_.text[place] != '\0' ? 1 : 0;
        } while (isInsideLetter(view_.text[place]));
        return place;
    }

    void insert(const char *letter) {
        const auto size = static_cast<int32_t>(textLength(letter));
        const int32_t end = length();
        if (view_.letters >= longestTyped || end + size >= count(view_.text)) {
            return;
        }
        for (int32_t i = end; i >= view_.caret; i--) {
            view_.text[i + size] = view_.text[i];
        }
        for (int32_t i = 0; i < size; i++) {
            view_.text[view_.caret + i] = letter[i];
        }
        view_.caret += size;
        view_.letters++;
    }

    /* The letter in front of the caret. */
    void erase() {
        const int32_t from = before(view_.caret);
        const int32_t size = view_.caret - from;
        if (size == 0) {
            return;
        }
        const int32_t end = length();
        for (int32_t i = from; i + size <= end; i++) {
            view_.text[i] = view_.text[i + size];
        }
        view_.caret = from;
        view_.letters--;
    }

    KeyboardView view_ = {};
    uint32_t repeated_ = 0; /* the button that went down last of those that repeat */
    int32_t heldTicks_ = 0;
    uint32_t stickWay_ = 0;
    int32_t unseen_ = 0; /* ticks */
    uint32_t openedAt_ = 0;
};

Keyboard keyboard;
void (*whenDone)(const char *text); /* nullptr while it is closed */
uint32_t withheld;                  /* buttons that nobody else sees before they are let go of */

Input without(Input input, uint32_t buttons) {
    input.held &= ~buttons;
    input.pressed &= ~buttons;
    input.released &= ~buttons;
    return input;
}

void endTyping(Ending ending) {
    void (*const done)(const char *text) = whenDone;
    char text[sizeof KeyboardView::text];
    TextWriter(text).append(keyboard.view().text);
    keyboard.close();
    whenDone = nullptr;
    if (ending == Ending::Confirmed) {
        done(text); /* which may ask for the next one */
    }
}

} // namespace

const char *letterAt(const KeyboardView &view, int32_t row, int32_t column) {
    if (!view.symbols) {
        return (view.shift == Shift::Off ? letters : capitals)[row][column];
    }
    switch (view.shift) {
    case Shift::Once:
        return accented[row][column];
    case Shift::On:
        return accentedCapitals[row][column];
    default:
        return symbols[row][column];
    }
}

void resetKeyboard() {
    resetSystemKeyboard();
    keyboard.close();
    whenDone = nullptr;
    withheld = 0;
}

bool isKeyboardShown() {
    return whenDone != nullptr;
}

bool isTyping() {
    return isKeyboardShown() || isSystemKeyboardOpen();
}

const KeyboardView &keyboardView() {
    return keyboard.view();
}

bool typeText(const char *title, const char *start, void (*done)(const char *text)) {
    if (!done || isTyping()) {
        return false;
    }
    if (config.systemKeyboard && areKnown(needs<systemKeyboardNeeds>)) {
        return openSystemKeyboard(title, start, done);
    }
    if (!isInPlay() || !isRenderReady()) {
        return false;
    }
    keyboard.open(title, start);
    whenDone = done;
    return true;
}

Input updateKeyboard(const Input &controller) {
    updateSystemKeyboard();
    if (!isKeyboardShown()) {
        const Input left = without(controller, withheld);
        withheld &= controller.held;
        return left;
    }
    withheld = controller.held;
    if (const Ending ending = keyboard.update(controller); ending != Ending::None) {
        endTyping(ending);
    }
    return {};
}

} // namespace ol
