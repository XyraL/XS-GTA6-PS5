#include "pcmods/mod.hpp"
#include "pcmods/pcmods.hpp"

/* The keyboard that mods for the PC want: keys to press from the menu, and the controller as some of them. */

using namespace ol;

namespace pcMods {

int32_t padMode;

namespace {

constexpr int64_t pressTime = 120; /* milliseconds */

struct Press {
    int32_t key = 0;
    int64_t until = 0;
};

FixedList<Press, 8> presses;

/* What a mod gets: the key, how often it repeats, its place on the keyboard, whether it is one of the additional keys,
 * whether Alt is held, whether it was down before, and whether it goes up. */
using KeyHandler = void OL_PC(uint32_t key, uint16_t repeats, uint8_t place, int32_t isAdditional, int32_t hasAlt,
                              int32_t wasDown, int32_t isUp);

void callHandler(const PcJob &job) {
    reinterpret_cast<KeyHandler *>(const_cast<void *>(job.function))(static_cast<uint32_t>(job.values[0]), 1, 0, 0, 0,
                                                                     static_cast<int32_t>(job.values[1]),
                                                                     static_cast<int32_t>(job.values[1]));
}

/* --- The controller ------------------------------------------------------------------------------------- */

struct PadKey {
    uint32_t button;
    int32_t key;
};

/* Windows has codes for its buttons too, which mods get at any time. */
constexpr PadKey padKeys[] = {
    {buttons::cross, 0xC3},   {buttons::circle, 0xC4},   {buttons::square, 0xC5},  {buttons::triangle, 0xC6},
    {buttons::r1, 0xC7},      {buttons::l1, 0xC8},       {buttons::l2, 0xC9},      {buttons::r2, 0xCA},
    {buttons::padUp, 0xCB},   {buttons::padDown, 0xCC},  {buttons::padLeft, 0xCD}, {buttons::padRight, 0xCE},
    {buttons::options, 0xCF}, {buttons::touchpad, 0xD0}, {buttons::l3, 0xD1},      {buttons::r3, 0xD2},
};

/* Up, down, left, right, enter and back. */
constexpr PadKey arrowKeys[] = {
    {buttons::padUp, 0x26},    {buttons::padDown, 0x28}, {buttons::padLeft, 0x25},
    {buttons::padRight, 0x27}, {buttons::cross, 0x0D},   {buttons::circle, 0x08},
};

/* 8, 2, 4, 6, 5 and 0. */
constexpr PadKey numberKeys[] = {
    {buttons::padUp, 0x68},    {buttons::padDown, 0x62}, {buttons::padLeft, 0x64},
    {buttons::padRight, 0x66}, {buttons::cross, 0x65},   {buttons::circle, 0x60},
};

List<const PadKey> keysOf(int32_t mode) {
    if (mode == 1) {
        return arrowKeys;
    }
    return mode == 2 ? List<const PadKey>(numberKeys) : List<const PadKey>();
}

void follow(List<const PadKey> keys) {
    for (const PadKey &key : keys) {
        const bool isHeld = !isMenuOpen() && padInput().isHeld(key.button);
        if (isHeld != isPcKeyDown(key.key)) {
            sendKey(key.key, isHeld);
        }
    }
}

void releaseAll(List<const PadKey> keys) {
    for (const PadKey &key : keys) {
        if (isPcKeyDown(key.key)) {
            sendKey(key.key, false);
        }
    }
}

int32_t lastMode;

/* The game does not see the buttons that are keys now. */
void updatePad() {
    if (padMode != lastMode) {
        releaseAll(keysOf(lastMode));
        lastMode = padMode;
        if (padMode == 0) {
            hideWhileHeld(0, 0);
        }
    }
    follow(padKeys);
    if (padMode != 0) {
        uint32_t used = 0;
        for (const PadKey &key : keysOf(padMode)) {
            used |= key.button;
        }
        hideWhileHeld(used, used);
        follow(keysOf(padMode));
    }
}

/* --- The page ----------------------------------------------------------------------------------------------- */

struct Key {
    const char *name;
    int32_t code;
};

constexpr Key functionKeys[] = {
    {"F1", 0x70}, {"F2", 0x71}, {"F3", 0x72}, {"F4", 0x73},  {"F5", 0x74},  {"F6", 0x75},
    {"F7", 0x76}, {"F8", 0x77}, {"F9", 0x78}, {"F10", 0x79}, {"F11", 0x7A}, {"F12", 0x7B},
};

constexpr Key otherKeys[] = {
    {"Insert", 0x2D},    {"Delete", 0x2E}, {"Home", 0x24}, {"End", 0x23},       {"Page up", 0x21},
    {"Page down", 0x22}, {"Enter", 0x0D},  {"Tab", 0x09},  {"Backspace", 0x08}, {"Space", 0x20},
};

constexpr Key numberPad[] = {
    {"Number pad 0", 0x60}, {"Number pad 1", 0x61}, {"Number pad 2", 0x62}, {"Number pad 3", 0x63},
    {"Number pad 4", 0x64}, {"Number pad 5", 0x65}, {"Number pad 6", 0x66}, {"Number pad 7", 0x67},
    {"Number pad 8", 0x68}, {"Number pad 9", 0x69}, {"Number pad *", 0x6A}, {"Number pad +", 0x6B},
    {"Number pad -", 0x6D}, {"Number pad .", 0x6E}, {"Number pad /", 0x6F},
};

constexpr const char *letterNames[] = {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K",    "L", "M",
                                       "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X",    "Y", "Z",
                                       "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", nullptr};
int32_t letter;

void press(int32_t key) {
    for (Press &other : presses) {
        if (other.key == key) {
            other.until = now() + pressTime;
            return;
        }
    }
    if (presses.add({.key = key, .until = now() + pressTime})) {
        sendKey(key, true);
    }
}

void pressRow(const Item &item) {
    press(item.context<Key>().code);
}

/* Their codes are the letters themselves. */
void pressLetter() {
    press(letterNames[letter][0]);
}

FixedList<Item, 48> items;

void addKeys(const char *title, List<const Key> keys) {
    items.add(Section(title));
    for (const Key &key : keys) {
        items.add(Action(key.name, pressRow).with(&key));
    }
}

void openKeys(const Page & /*page*/) {
    items.clear();
    addKeys("F keys", functionKeys);
    items.add(Section("Letters and digits"));
    items.add(Choice("Letter or digit", letter, letterNames)
                  .onConfirm(pressLetter)
                  .about("Left and right pick one, and Cross presses it"));
    addKeys("Other keys", otherKeys);
    addKeys("Number pad", numberPad);
    keysPage.items = items;
}

} // namespace

bool usesController() {
    return padMode != 0;
}

Page keysPage = {.title = "Press a Key", .opened = openKeys};

void sendKey(int32_t key, bool isDown) {
    setPcKey(key, isDown);
    for (int32_t mod = 0; mod < mostPcMods; mod++) {
        if (!running[mod].isUsed) {
            continue;
        }
        for (const void *const handler : running[mod].keyHandlers) {
            addPcJob(mod, {.work = callHandler,
                           .function = handler,
                           .values = {static_cast<uint64_t>(key), static_cast<uint64_t>(isDown ? 0 : 1)}});
        }
    }
}

void updateKeys() {
    for (int32_t i = presses.size() - 1; i >= 0; i--) {
        if (presses[i].until <= now()) {
            sendKey(presses[i].key, false);
            presses.remove(i);
        }
    }
    updatePad();
}

void releaseKeys() {
    for (int32_t key = 0; key < pcKeyCount; key++) {
        setPcKey(key, false);
    }
    presses.clear();
    if (lastMode != 0) {
        hideWhileHeld(0, 0);
    }
    lastMode = 0;
    padMode = 0;
}

} // namespace pcMods
