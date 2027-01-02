#pragma once

#include "core/keyboard.hpp"
#include "game.hpp"

#include <string>

/* Types on the keyboard of the menu with the controller, as a player does. */

namespace ol::fake {

class Keyboard {
  public:
    /* Replaces what is there and confirms it. */
    static void confirm(const char *text) {
        clear();
        type(text);
        test::press(buttons::r2);
        test::frame();
    }

    static void cancel() {
        test::press(buttons::circle);
        test::frame();
    }

    static void clear() {
        while (keyboardView().caret < static_cast<int32_t>(std::string(keyboardView().text).size())) {
            test::press(buttons::r1);
        }
        while (keyboardView().letters > 0) {
            test::press(buttons::square);
        }
    }

    /* Goes to the key of each letter and presses Cross. A letter without a key is left out. */
    static void type(const std::string &text) {
        for (size_t i = 0; i < text.size();) {
            size_t size = 1;
            while (i + size < text.size() && (static_cast<uint8_t>(text[i + size]) & 0xC0U) == 0x80) {
                size++;
            }
            typeLetter(text.substr(i, size));
            i += size;
        }
    }

    static void goTo(int32_t row, int32_t column) {
        while (isTyping() && keyboardView().row != row) {
            test::press(buttons::padDown);
        }
        const int32_t across = row == letterRows ? columnsOfWideKey : 1;
        while (isTyping() && keyboardView().column / across != column / across) {
            test::press(buttons::padRight);
        }
    }

    static std::string title() { return keyboardView().title; }
    static std::string text() { return keyboardView().text; }

  private:
    static void typeLetter(const std::string &letter) {
        if (letter == " ") {
            test::press(buttons::triangle);
            return;
        }
        for (const bool symbols : {false, true}) {
            for (const Shift shift : {Shift::Off, Shift::Once, Shift::On}) {
                const KeyboardView layer = {.symbols = symbols, .shift = shift};
                for (int32_t key = 0; key < letterRows * keyColumns; key++) {
                    if (letterAt(layer, key / keyColumns, key % keyColumns) == letter) {
                        use(layer);
                        goTo(key / keyColumns, key % keyColumns);
                        test::press(buttons::cross);
                        return;
                    }
                }
            }
        }
    }

    static void use(const KeyboardView &layer) {
        if (keyboardView().symbols != layer.symbols) {
            test::press(buttons::l3);
        }
        while (keyboardView().shift != layer.shift) {
            test::press(buttons::l2);
        }
    }
};

} // namespace ol::fake
