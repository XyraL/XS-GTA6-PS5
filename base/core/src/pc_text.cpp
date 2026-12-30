#include "core/pc_mods.hpp"
#include "ol/text.hpp"

namespace ol::pc {

namespace {

constexpr uint32_t unknownCharacter = 0xfffd;

/* The next character of a text in UTF-8. */
uint32_t readNarrow(const uint8_t *&at, const uint8_t *end) {
    const uint8_t first = *at++;
    if (first < 0x80) {
        return first;
    }
    const int32_t more = first >= 0xf0 ? 3 : (first >= 0xe0 ? 2 : (first >= 0xc0 ? 1 : 0));
    if (more == 0 || end - at < more) {
        return unknownCharacter;
    }
    uint32_t character = first & (0x3fU >> static_cast<uint32_t>(more));
    for (int32_t i = 0; i < more; i++) {
        if ((at[i] & 0xc0U) != 0x80) {
            return unknownCharacter;
        }
        character = (character << 6U) | (at[i] & 0x3fU);
    }
    at += more;
    return character;
}

uint32_t readWide(const Wide *&at, const Wide *end) {
    const uint32_t first = *at++;
    const bool isPair = first >= 0xd800 && first < 0xdc00 && at < end && *at >= 0xdc00 && *at < 0xe000;
    return isPair ? 0x10000U + ((first - 0xd800U) << 10U) + (*at++ - 0xdc00U) : first;
}

} // namespace

size_t wideLength(const Wide *text) {
    size_t length = 0;
    while (text[length] != 0) {
        length++;
    }
    return length;
}

size_t toWide(const char *text, size_t length, Wide *out, size_t room) {
    size_t used = 0;
    const auto add = [&](uint32_t value) {
        if (used < room) {
            out[used] = static_cast<Wide>(value);
        }
        used++;
    };
    const auto *at = reinterpret_cast<const uint8_t *>(text);
    for (const uint8_t *const end = at + length; at < end;) {
        const uint32_t character = readNarrow(at, end);
        if (character < 0x10000) {
            add(character);
        } else {
            add(0xd800U + ((character - 0x10000U) >> 10U));
            add(0xdc00U + ((character - 0x10000U) & 0x3ffU));
        }
    }
    return used;
}

size_t toNarrow(const Wide *text, size_t length, char *out, size_t room) {
    size_t used = 0;
    for (const Wide *const end = text + length; text < end;) {
        const uint32_t character = readWide(text, end);
        const uint32_t size = character < 0x80 ? 1 : (character < 0x800 ? 2 : (character < 0x10000 ? 3 : 4));
        constexpr uint32_t firstBits[] = {0, 0, 0xc0, 0xe0, 0xf0};
        for (uint32_t i = 0; i < size; i++) {
            const uint32_t bits = character >> (6U * (size - 1 - i));
            if (used < room) {
                out[used] = static_cast<char>(i == 0 ? (bits | firstBits[size]) : ((bits & 0x3fU) | 0x80U));
            }
            used++;
        }
    }
    return used;
}

int32_t compareLetters(const char *a, const char *b, size_t size) {
    for (size_t i = 0; i < size; i++) {
        const int32_t first = libc::toLower(static_cast<uint8_t>(a[i]));
        const int32_t second = libc::toLower(static_cast<uint8_t>(b[i]));
        if (first != second || first == 0) {
            return first - second;
        }
    }
    return 0;
}

/* --- Formats ---------------------------------------------------------------------------------------- */

namespace {

/* What libc::formatList() takes. All arguments are where those go that do not fit into registers, which is how Windows
 * passes them. */
struct ArgumentList {
    uint32_t usedRegisters;
    uint32_t usedNumbers;
    const void *others;
    const void *registers;
};

int32_t formatPlain(char *out, size_t size, const char *format, const uint64_t *arguments) {
    ArgumentList list[1] = {{.usedRegisters = 48, .usedNumbers = 176, .others = arguments, .registers = nullptr}};
    va_list ready;
    static_assert(sizeof ready == sizeof list, "it must be as the processor's rules say");
    __builtin_memcpy(&ready, list, sizeof ready);
    return libc::formatList(out, size, format, ready);
}

/* One conversion, such as %-5.2f. */
struct Conversion {
    char text[32] = {'%'}; /* as we take it */
    int32_t arguments = 0;
    bool isText = false;
    bool isWideText = false;
    const char *end = nullptr;
};

bool isOneOf(char letter, const char *all) {
    for (; *all != '\0'; all++) {
        if (*all == letter) {
            return true;
        }
    }
    return false;
}

Conversion readConversion(const char *at, bool isWide) {
    Conversion result;
    size_t used = 1;
    const auto add = [&](char letter) {
        if (used < sizeof result.text - 4) {
            result.text[used++] = letter;
        }
    };
    at++;
    for (; *at != '\0' && isOneOf(*at, "-+ #0123456789.*"); at++) {
        result.arguments += *at == '*' ? 1 : 0;
        add(*at);
    }
    /* A long number has 32 bits there, unless it is a long long one. */
    bool isLong = false;
    bool isShort = false;
    bool isWideLetter = false;
    while (*at != '\0' && isOneOf(*at, "hlLwzjtqI")) {
        if (*at == 'I' && at[1] == '6' && at[2] == '4') {
            isLong = true;
            at += 3;
        } else if (*at == 'I' && at[1] == '3' && at[2] == '2') {
            at += 3;
        } else if (*at == 'l' && at[1] == 'l') {
            isLong = true;
            at += 2;
        } else {
            isLong |= isOneOf(*at, "zjtqI");
            isShort |= *at == 'h';
            isWideLetter |= *at == 'l' || *at == 'w';
            at++;
        }
    }
    const char kind = *at;
    result.isText = kind == 's' || kind == 'S';
    const bool isOther = kind == 'S';
    result.isWideText = result.isText && !isShort && (isWideLetter || isWide != isOther);
    if (isOneOf(kind, "diouxX") && isLong) {
        add('l');
        add('l');
    } else if (isOneOf(kind, "diouxX") && isShort) {
        add('h');
    }
    add(isOther ? 's' : kind);
    result.arguments += kind == '\0' || kind == '%' ? 0 : 1;
    result.end = kind == '\0' ? at : at + 1;
    return result;
}

} // namespace

int32_t formatText(char *out, size_t size, const char *format, const uint64_t *arguments, bool isWide) {
    size_t length = 0;
    const auto rest = [&] { return length < size ? size - length : 0; };
    while (*format != '\0') {
        if (*format != '%') {
            if (rest() > 1) {
                out[length] = *format;
            }
            length++;
            format++;
            continue;
        }
        const Conversion conversion = readConversion(format, isWide);
        format = conversion.end;
        uint64_t values[3] = {};
        for (int32_t i = 0; i < conversion.arguments && i < count(values); i++) {
            values[i] = *arguments++;
        }
        uint64_t &last = values[conversion.arguments > 0 ? conversion.arguments - 1 : 0];
        char narrow[512];
        if (conversion.isText && last == 0) {
            last = reinterpret_cast<uint64_t>("(null)");
        } else if (conversion.isWideText) {
            copyNarrow(narrow, reinterpret_cast<const Wide *>(last));
            last = reinterpret_cast<uint64_t>(narrow);
        }
        char nothing = '\0';
        const int32_t added = formatPlain(rest() > 0 ? out + length : &nothing, rest(), conversion.text, values);
        length += added > 0 ? static_cast<size_t>(added) : 0;
    }
    if (size > 0) {
        out[length < size ? length : size - 1] = '\0';
    }
    return static_cast<int32_t>(length);
}

} // namespace ol::pc
