#include "vehicle/plate.hpp"

#include "vehicle/drawing.hpp"

using namespace ol;

namespace {

constexpr int32_t characters = plate::longest;

/* The pieces that a vehicle is drawn with. */
constexpr uintptr_t groupCount = 0x844;
constexpr uintptr_t groupList = 0x848;
constexpr uintptr_t groupFlags = 0x9b;
constexpr uint8_t hasPlate = 2;
constexpr uintptr_t pieceCount = 0x14;
constexpr uintptr_t pieceList = 0x18;
constexpr int32_t plateKind = 9;

/* In a piece that shows a plate. The first one also has the plate itself. */
constexpr uintptr_t shownGlyphs = 0x1e8;
constexpr uintptr_t plateFont = 0x148 + 0x88;

/* Which picture each character has. */
struct Font {
    uint8_t firstDigit;
    uint8_t firstLetter;
    uint8_t unknown;
    uint8_t space;
};

/* The game keeps them as two numbers, with the first character on top. */
struct Glyphs {
    uint32_t halves[2];
};

uint8_t glyphOf(const Font &font, char character) {
    if (character >= '0' && character <= '9') {
        return static_cast<uint8_t>(font.firstDigit + (character - '0'));
    }
    if (character >= 'A' && character <= 'Z') {
        return static_cast<uint8_t>(font.firstLetter + (character - 'A'));
    }
    return font.space;
}

Glyphs glyphsOf(const Font &font, const char *text) {
    const auto length = static_cast<int32_t>(textLength(text));
    const int32_t before = length < characters ? (characters - length) / 2 : 0;
    Glyphs glyphs = {};
    for (int32_t i = 0; i < characters; i++) {
        const int32_t at = i - before;
        uint32_t &half = glyphs.halves[i / 4];
        half = (half << 8U) | glyphOf(font, at >= 0 && at < length ? text[at] : ' ');
    }
    return glyphs;
}

/* The character with this picture, or a space. */
char characterOf(const Font &font, uint8_t glyph) {
    constexpr uint8_t digits = 10;
    constexpr uint8_t letters = 26;
    if (glyph >= font.firstDigit && glyph < font.firstDigit + digits) {
        return static_cast<char>('0' + (glyph - font.firstDigit));
    }
    if (glyph >= font.firstLetter && glyph < font.firstLetter + letters) {
        return static_cast<char>('A' + (glyph - font.firstLetter));
    }
    return ' ';
}

/* 0 when it has none, or a plain one without a font. */
uintptr_t fontOf(uintptr_t piece) {
    const uintptr_t font = memory::follow(piece + plateFont, 0x10);
    const uintptr_t data = font ? memory::readPointer(font) : 0;
    return data && memory::read<uint16_t>(data + 0x18) != 0 ? data + 0x54 : 0;
}

/* Calls it for each piece in the groups with plates, until it returns false. */
template <typename Visit> void eachPlatePiece(uintptr_t drawing, Visit visit) {
    constexpr uint32_t most = 256;
    const auto groups = memory::read<uint32_t>(drawing + groupCount);
    const uintptr_t list = memory::readPointer(drawing + groupList);
    for (uint32_t i = 0; list && i < groups && groups <= most; i++) {
        const uintptr_t group = memory::readPointer(list + (i * sizeof(uintptr_t)));
        if (!group || (memory::read<uint8_t>(group + groupFlags) & hasPlate) == 0) {
            continue;
        }
        const auto pieces = memory::read<uint32_t>(group + pieceCount);
        for (uint32_t j = 0; j < pieces && pieces <= most; j++) {
            const uintptr_t piece = memory::readPointer(group + pieceList + (j * sizeof(uintptr_t)));
            if (piece && !visit(piece)) {
                return;
            }
        }
    }
}

/* Only what a plate can show. A letter that it does not have becomes a space. */
void fitToPlate(char (&out)[characters + 1], const char *text) {
    int32_t used = 0;
    for (; *text != '\0' && used < characters; text++) {
        const char letter = *text >= 'a' && *text <= 'z' ? static_cast<char>(*text - 'a' + 'A') : *text;
        const bool isShown = (letter >= '0' && letter <= '9') || (letter >= 'A' && letter <= 'Z');
        const bool isInsideLetter = (static_cast<uint8_t>(letter) & 0xC0U) == 0x80U;
        if (!isInsideLetter) {
            out[used++] = isShown ? letter : ' ';
        }
    }
    out[used] = '\0';
}

char ownText[characters + 1];

void useText(const char *text) {
    if (!plate::write(Player::current().lastVehicle(), text)) {
        showHelp("There is no vehicle with a license plate.");
    }
}

constexpr Setting settings[] = {
    {"own_plate", ownText},
};

} // namespace

namespace plate {

int32_t choice;
const char *const texts[] = {
    "HELLO",  "BOSS",     "KING",    "QUEEN",    "TURBO",    "DRIFT",    "TOO FAST",
    "SLOW",   "LATE",     "LUCKY 7", "NUMBER 1", "SUNSHINE", "BEACH",    "HOLIDAY",
    "4 SALE", "NOT MINE", "OOPS",    "BYE BYE",  "NO PLATE", "00000000", nullptr,
};

namespace {

/* Of a vehicle, or 0. */
uintptr_t fontIn(uintptr_t drawing) {
    uintptr_t font = 0;
    if (drawing) {
        eachPlatePiece(drawing, [&font](uintptr_t piece) {
            const uintptr_t kind = memory::readPointer(piece);
            if (kind && memory::read<int32_t>(kind - 0x14) == plateKind) {
                font = fontOf(piece);
            }
            return font == 0;
        });
    }
    return font;
}

} // namespace

bool read(const Vehicle &vehicle, char (&out)[longest + 1]) {
    const uintptr_t drawing = drawingOf(vehicle.object()).drawing;
    const uintptr_t font = fontIn(drawing);
    out[0] = '\0';
    if (!font) {
        return false;
    }
    Glyphs glyphs = {};
    eachPlatePiece(drawing, [&glyphs](uintptr_t piece) {
        glyphs = memory::read<Glyphs>(piece + shownGlyphs);
        return false;
    });
    const auto known = memory::read<Font>(font);
    int32_t length = 0;
    int32_t used = 0;
    for (int32_t i = 0; i < longest; i++) {
        constexpr uint32_t bits = 8;
        const uint32_t shift = (3U - (static_cast<uint32_t>(i) % 4U)) * bits;
        const char character = characterOf(known, static_cast<uint8_t>(glyphs.halves[i / 4] >> shift));
        if (character != ' ' || used > 0) {
            out[used++] = character;
        }
        length = character != ' ' ? used : length;
    }
    out[length] = '\0';
    return true;
}

bool write(const Vehicle &vehicle, const char *text) {
    const uintptr_t drawing = drawingOf(vehicle.object()).drawing;
    const uintptr_t font = fontIn(drawing);
    if (!font) {
        return false;
    }
    const Glyphs glyphs = glyphsOf(memory::read<Font>(font), text);
    eachPlatePiece(drawing, [&glyphs](uintptr_t piece) { return memory::write<Glyphs>(piece + shownGlyphs, glyphs); });
    return true;
}

void useChoice() {
    useText(texts[choice]);
}

void typeOwn() {
    typeText("License plate", ownText, [](const char *text) {
        fitToPlate(ownText, text);
        useText(ownText);
    });
}

void useRandom() {
    menu::natives::vehicleRandomPlate.call(Player::current().lastVehicle());
}

} // namespace plate

const Feature plateFeature = {.settings = settings};
