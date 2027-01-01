#include "ol_loader/model_checks.hpp"

#include <algorithm>
#include <array>
#include <iterator>

#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

constexpr size_t shownSize = 16;
using CodeBytes = std::array<uint8_t, shownSize>;

struct NamedFunction {
    const char *name;
    AddressId id;
};

constexpr NamedFunction functions[] = {
    {.name = "raw files, add", .id = addresses::rawFilesAdd},
    {.name = "raw files, order", .id = addresses::rawFilesOrder},
    {.name = "stream, can drop", .id = addresses::streamCanDrop},
    {.name = "stream, drop", .id = addresses::streamDrop},
    {.name = "file device", .id = addresses::fileDevice},
    {.name = "disk, read", .id = addresses::diskRead},
};

/* Functions that the list of raw files leads to. */
struct Slot {
    const char *name;
    uint64_t place;
};

constexpr Slot slots[] = {
    {.name = "raw files, short name", .place = 0x2a8},
    {.name = "raw files, long name", .place = 0x2b0},
    {.name = "raw files, kind", .place = 0x2b8},
};

bool endsWith(std::span<const uint8_t> bytes, std::span<const uint8_t> end) {
    return bytes.size() >= end.size() && std::ranges::equal(bytes.last(end.size()), end);
}

/* What compilers put between functions, apart from single bytes. */
bool endsWithFiller(std::span<const uint8_t> before) {
    static constexpr uint8_t fill3[] = {0x0f, 0x1f, 0x00};
    static constexpr uint8_t fill4[] = {0x0f, 0x1f, 0x40, 0x00};
    static constexpr uint8_t fill5[] = {0x0f, 0x1f, 0x44, 0x00, 0x00};
    static constexpr uint8_t fill7[] = {0x0f, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00};
    static constexpr uint8_t fill8[] = {0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
    static constexpr uint8_t trap[] = {0x0f, 0x0b};
    constexpr uint8_t ret = 0xc3;
    constexpr uint8_t breakpoint = 0xcc;
    constexpr uint8_t nothing = 0x90;
    if (before.empty()) {
        return false;
    }
    const uint8_t last = before.back();
    return last == ret || last == breakpoint || last == nothing || endsWith(before, trap) || endsWith(before, fill3) ||
           endsWith(before, fill4) || endsWith(before, fill5) || endsWith(before, fill7) || endsWith(before, fill8);
}

std::string textOf(const CodeBytes &bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    for (const uint8_t byte : bytes) {
        text += digits[byte >> 4U];
        text += digits[byte & 0xfU];
    }
    return text;
}

/* In the log with its first bytes, to compare them with in the next version. */
bool isFunction(const Game &game, const char *name, uint64_t address) {
    const uint64_t end = game.address(addresses::codeEnd);
    if (address < game.base + shownSize || address >= end - shownSize) {
        log("models: ", name, " at ", Hex{address}, " is not in the code");
        return false;
    }
    CodeBytes before = {};
    CodeBytes after = {};
    const bool isRead = game.process.readBytes(address - shownSize, before) && game.process.readBytes(address, after);
    const bool isGood = isRead && isFunctionStart(before, after);
    log("models: ", name, " ", Hex{address - game.base}, " ", textOf(after), isGood ? " ok" : " NO FUNCTION");
    return isGood;
}

} // namespace

bool isFunctionStart(std::span<const uint8_t> before, std::span<const uint8_t> after) {
    static constexpr uint8_t usual[] = {0x55, 0x48, 0x89, 0xe5};
    const bool isCode = std::ranges::any_of(after, [](uint8_t byte) { return byte != 0 && byte != 0xcc; });
    const bool isUsual = after.size() >= std::size(usual) && std::ranges::equal(after.first(std::size(usual)), usual);
    return isCode && (isUsual || endsWithFiller(before));
}

const char *checkModelFunctions(const Game &game) {
    constexpr const char *wrongFunction = "This version of the game has other functions than expected";
    bool isGood = true; /* all of them are looked at, for the log */
    for (const NamedFunction &function : functions) {
        const uint64_t address = game.address(function.id);
        if (address == unknownOffset) {
            log("models: ", function.name, " is not known for this version");
            return "This version of the game is not known well enough for it";
        }
        isGood = isFunction(game, function.name, address) && isGood;
    }
    const uint64_t rawFiles = game.process.readPointer(game.address(addresses::rawFiles));
    const uint64_t table = game.process.readPointer(rawFiles);
    for (const Slot &slot : slots) {
        isGood = isFunction(game, slot.name, table == 0 ? 0 : game.process.readPointer(table + slot.place)) && isGood;
    }
    return isGood ? nullptr : wrongFunction;
}

} // namespace ol::loader
