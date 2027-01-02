#pragma once

#include "ol/input.hpp"
#include "ol/keyboard.hpp"
#include "ol/theme.hpp"

namespace ol {

inline constexpr int32_t keyColumns = 10;
inline constexpr int32_t letterRows = 4; /* one more row below them has the wide keys */
inline constexpr int32_t keyRows = letterRows + 1;

enum class WideKey : uint8_t { Shift, Symbols, Space, Delete, Done };

inline constexpr int32_t wideKeys = 5;
inline constexpr int32_t columnsOfWideKey = keyColumns / wideKeys;

/* Once is for one letter. In place of the symbols, it is for small letters with an accent and On for large ones. */
enum class Shift : uint8_t { Off, Once, On };

/* What the keyboard shows. */
struct KeyboardView {
    bool open = false;
    bool symbols = false; /* in place of the letters */
    bool caretShines = false;
    Shift shift = Shift::Off;
    int32_t row = 0; /* of the chosen key */
    int32_t column = 0;
    int32_t letters = 0; /* in the text */
    int32_t caret = 0;   /* the bytes of the text before it */
    char title[96];
    char text[(longestTyped * 3) + 1];
};

/* What a key types. */
const char *letterAt(const KeyboardView &view, int32_t row, int32_t column);

/* Forgets a keyboard that is open. */
void resetKeyboard();

/* Call once per game frame. Returns what the keyboard leaves of the controller for everything else. */
Input updateKeyboard(const Input &controller);

/* Whether our own keyboard is open, which has the whole controller. */
bool isKeyboardShown();

const KeyboardView &keyboardView();

/* Render side. The objects are made when the keyboard is shown for the first time. */
void renderKeyboard(const KeyboardView &view, const Theme &theme);
void forgetKeyboardObjects();

} // namespace ol
