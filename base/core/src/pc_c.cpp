#include "core/pc_mods.hpp"
#include "ol/game.hpp"
#include "ol/random.hpp"
#include "ol/text.hpp"

/* The C library that mods come with on Windows. Most of them bring their own copy, which only needs the functions of
 * pc_windows.cpp. The others ask for these by name. */

namespace ol::pc {

namespace {

constexpr int32_t isInvalid = 22; /* the error for a value that makes no sense */
constexpr int32_t isTooSmall = 34;
constexpr size_t cutsOff = SIZE_MAX; /* a text may be cut off instead */

uint64_t OL_PC answerNo() {
    return 0;
}

uint64_t OL_PC answerYes() {
    return 1;
}

/* --- Memory ------------------------------------------------------------------------------------------- */

void *OL_PC takeEmpty(uint64_t count, uint64_t size) {
    return size != 0 && count > UINT64_MAX / size ? nullptr : allocateEmpty(count * size);
}

void *OL_PC take(uint64_t size) {
    return allocate(size);
}

/* For C++, which wants an exception when there is none. */
void *OL_PC takeForCpp(uint64_t size) {
    void *const memory = allocate(size);
    if (!memory) {
        failPcMod("There is not enough memory for it");
    }
    return memory;
}

void OL_PC give(void *memory) {
    release(memory);
}

void *OL_PC change(void *memory, uint64_t size) {
    if (memory && size == 0) {
        release(memory);
        return nullptr;
    }
    return resize(memory, size);
}

uint64_t OL_PC sizeOfMemory(const void *memory) {
    return sizeOf(memory);
}

void *OL_PC takeAligned(uint64_t size, uint64_t alignment) {
    return allocateAligned(size, alignment);
}

void OL_PC giveAligned(void *memory) {
    releaseAligned(memory);
}

void *OL_PC copyMemory(void *out, const void *from, uint64_t size) {
    return __builtin_memcpy(out, from, size);
}

void *OL_PC moveMemory(void *out, const void *from, uint64_t size) {
    return __builtin_memmove(out, from, size);
}

int32_t OL_PC copyMemorySafely(void *out, uint64_t room, const void *from, uint64_t size) {
    if (size > room) {
        return isTooSmall;
    }
    __builtin_memmove(out, from, size);
    return 0;
}

void *OL_PC fillMemory(void *out, int32_t value, uint64_t size) {
    return __builtin_memset(out, value, size);
}

int32_t OL_PC compareMemory(const void *a, const void *b, uint64_t size) {
    return libc::compareBytes(a, b, size);
}

const void *OL_PC findInMemory(const void *bytes, int32_t byte, uint64_t size) {
    return libc::findByte(bytes, byte, size);
}

/* --- Text of both kinds ---------------------------------------------------------------------------------- */

template <typename T> uint64_t OL_PC lengthOf(const T *text) {
    uint64_t length = 0;
    while (text[length] != 0) {
        length++;
    }
    return length;
}

template <typename T> uint64_t OL_PC lengthUpTo(const T *text, uint64_t most) {
    uint64_t length = 0;
    while (length < most && text[length] != 0) {
        length++;
    }
    return length;
}

template <typename T> uint32_t code(T letter) {
    constexpr uint32_t bits = sizeof(T) * 8;
    return static_cast<uint32_t>(letter) & (UINT32_MAX >> (32 - bits));
}

template <typename T> uint32_t lower(T letter) {
    const uint32_t value = code(letter);
    return value < 0x80 ? static_cast<uint32_t>(libc::toLower(static_cast<int>(value))) : value;
}

template <typename T, bool isExact> int32_t OL_PC comparePart(const T *a, const T *b, uint64_t size) {
    for (uint64_t i = 0; i < size; i++) {
        const uint32_t first = isExact ? code(a[i]) : lower(a[i]);
        const uint32_t second = isExact ? code(b[i]) : lower(b[i]);
        if (first != second) {
            return first < second ? -1 : 1;
        }
        if (first == 0) {
            break;
        }
    }
    return 0;
}

template <typename T, bool isExact> int32_t OL_PC compareAll(const T *a, const T *b) {
    return comparePart<T, isExact>(a, b, SIZE_MAX);
}

template <typename T> T *OL_PC copyAll(T *out, const T *text) {
    __builtin_memcpy(out, text, (lengthOf(text) + 1) * sizeof(T));
    return out;
}

template <typename T> T *OL_PC copyPart(T *out, const T *text, uint64_t size) {
    const uint64_t length = lengthUpTo(text, size);
    __builtin_memcpy(out, text, length * sizeof(T));
    __builtin_memset(out + length, 0, (size - length) * sizeof(T));
    return out;
}

template <typename T> T *OL_PC addAll(T *out, const T *text) {
    copyAll(out + lengthOf(out), text);
    return out;
}

template <typename T> T *OL_PC addPart(T *out, const T *text, uint64_t size) {
    T *const end = out + lengthOf(out);
    const uint64_t length = lengthUpTo(text, size);
    __builtin_memcpy(end, text, length * sizeof(T));
    end[length] = 0;
    return out;
}

template <typename T> int32_t OL_PC copyPartSafely(T *out, uint64_t room, const T *text, uint64_t size) {
    if (!out || room == 0) {
        return isInvalid;
    }
    const uint64_t length = text ? lengthUpTo(text, size == cutsOff ? room - 1 : size) : 0;
    if (length >= room) {
        *out = 0;
        return isTooSmall;
    }
    __builtin_memcpy(out, text, length * sizeof(T));
    out[length] = 0;
    return 0;
}

template <typename T> int32_t OL_PC copySafely(T *out, uint64_t room, const T *text) {
    return copyPartSafely(out, room, text, text ? lengthOf(text) : 0);
}

template <typename T> int32_t OL_PC addPartSafely(T *out, uint64_t room, const T *text, uint64_t size) {
    const uint64_t used = out ? lengthUpTo(out, room) : 0;
    return copyPartSafely(out ? out + used : out, room - used, text, size);
}

template <typename T> int32_t OL_PC addSafely(T *out, uint64_t room, const T *text) {
    return addPartSafely(out, room, text, text ? lengthOf(text) : 0);
}

template <typename T> const T *OL_PC findFirst(const T *text, int32_t letter) {
    for (;; text++) {
        if (*text == static_cast<T>(letter)) {
            return text;
        }
        if (*text == 0) {
            return nullptr;
        }
    }
}

template <typename T> const T *OL_PC findLast(const T *text, int32_t letter) {
    const T *found = nullptr;
    for (const T *at = findFirst(text, letter); at; at = *at != 0 ? findFirst(at + 1, letter) : nullptr) {
        found = at;
    }
    return found;
}

template <typename T> const T *OL_PC findPart(const T *text, const T *part) {
    const uint64_t length = lengthOf(part);
    for (; comparePart<T, true>(text, part, length) != 0; text++) {
        if (*text == 0) {
            return nullptr;
        }
    }
    return text;
}

/* How many letters at the start are among the others, or are not. */
template <typename T, bool areIn> uint64_t OL_PC countLetters(const T *text, const T *letters) {
    uint64_t length = 0;
    while (text[length] != 0 && (findFirst(letters, text[length]) != nullptr) == areIn) {
        length++;
    }
    return length;
}

template <typename T> const T *OL_PC findAnyOf(const T *text, const T *letters) {
    const T *const found = text + countLetters<T, false>(text, letters);
    return *found != 0 ? found : nullptr;
}

template <typename T> T *OL_PC nextWord(T *text, const T *between, T **rest) {
    T *start = text ? text : *rest;
    if (!start) {
        return nullptr;
    }
    start += countLetters<T, true>(start, between);
    T *const end = start + countLetters<T, false>(start, between);
    const bool isLast = *end == 0;
    *end = 0;
    *rest = isLast ? end : end + 1;
    return start != end ? start : nullptr;
}

template <typename T> T *OL_PC nextWordOld(T *text, const T *between) {
    static T *rest; /* no mod waits in the middle of a line */
    return nextWord(text, between, &rest);
}

template <typename T> T *OL_PC duplicate(const T *text) {
    auto *const copy = static_cast<T *>(allocate((lengthOf(text) + 1) * sizeof(T)));
    return copy ? copyAll(copy, text) : nullptr;
}

template <typename T, bool isUp> T *OL_PC changeLetters(T *text) {
    for (T *at = text; *at != 0; at++) {
        if (code(*at) < 0x80) {
            const auto letter = static_cast<int>(*at);
            *at = static_cast<T>(isUp ? libc::toUpper(letter) : libc::toLower(letter));
        }
    }
    return text;
}

/* --- Letters ------------------------------------------------------------------------------------------------ */

template <int (*test)(int)> int32_t OL_PC letter(int32_t value) {
    constexpr int32_t mostPlain = 0x7f;
    return value >= 0 && value <= mostPlain ? test(value) : 0;
}

template <int (*change)(int)> int32_t OL_PC changed(int32_t value) {
    constexpr int32_t mostPlain = 0x7f;
    return value >= 0 && value <= mostPlain ? change(value) : value;
}

int isPrintable(int value) {
    return libc::isGraph(value) != 0 || value == ' ' ? 1 : 0;
}

/* --- Numbers in text ------------------------------------------------------------------------------------------ */

template <typename T> uint64_t readWhole(const T *text, const T **end, int32_t base, bool &isNegative, bool &isLarge) {
    const T *at = text;
    while (code(*at) < 0x80 && libc::isSpace(static_cast<int>(*at)) != 0) {
        at++;
    }
    isNegative = *at == '-';
    at += *at == '-' || *at == '+' ? 1 : 0;
    const auto digitOf = [](T letter) {
        const uint32_t small = lower(letter);
        constexpr int32_t none = 99;
        constexpr int32_t ten = 10;
        return small >= '0' && small <= '9'   ? static_cast<int32_t>(small - '0')
               : small >= 'a' && small <= 'z' ? static_cast<int32_t>(small - 'a') + ten
                                              : none;
    };
    constexpr int32_t hexadecimal = 16;
    constexpr int32_t octal = 8;
    constexpr int32_t decimal = 10;
    const bool isHex = at[0] == '0' && lower(at[1]) == 'x' && digitOf(at[2]) < hexadecimal;
    if ((base == 0 || base == hexadecimal) && isHex) {
        base = hexadecimal;
        at += 2;
    }
    base = base == 0 ? (*at == '0' ? octal : decimal) : base;
    uint64_t number = 0;
    const T *const start = at;
    isLarge = false;
    for (; digitOf(*at) < base; at++) {
        uint64_t next = 0;
        isLarge |= __builtin_mul_overflow(number, static_cast<uint64_t>(base), &next) ||
                   __builtin_add_overflow(next, static_cast<uint64_t>(digitOf(*at)), &number);
    }
    if (end) {
        *end = at == start ? text : at;
    }
    return isLarge ? UINT64_MAX : number;
}

template <typename T, typename Number> Number OL_PC wholeNumber(const T *text, const T **end, int32_t base) {
    bool isNegative = false;
    bool isLarge = false;
    const uint64_t size = readWhole(text, end, base, isNegative, isLarge);
    constexpr bool isSigned = static_cast<Number>(-1) < static_cast<Number>(1);
    constexpr auto bits = static_cast<uint32_t>(sizeof(Number) * 8);
    constexpr uint64_t largest = isSigned ? (uint64_t{1} << (bits - 1)) - 1 : static_cast<Number>(-1);
    if (isLarge || size > largest + (isSigned && isNegative ? 1 : 0)) {
        return static_cast<Number>(isSigned && isNegative ? largest + 1 : largest);
    }
    return static_cast<Number>(isNegative ? 0 - size : size);
}

template <typename T, typename Number> Number OL_PC plainNumber(const T *text) {
    constexpr int32_t decimal = 10;
    return wholeNumber<T, Number>(text, nullptr, decimal);
}

double OL_PC longNumber(const char *text, const char **end) {
    const uint16_t before = libc::setNumberMode(libc::wideNumbers);
    char *last = nullptr;
    const double number = libc::toDouble(text, &last);
    libc::setNumberMode(before);
    if (end) {
        *end = last;
    }
    return number;
}

float OL_PC shortNumber(const char *text, const char **end) {
    return static_cast<float>(longNumber(text, end));
}

double OL_PC plainLongNumber(const char *text) {
    return longNumber(text, nullptr);
}

double OL_PC wideNumber(const Wide *text, const Wide **end) {
    char narrow[64];
    copyNarrow(narrow, text);
    const char *last = nullptr;
    const double number = longNumber(narrow, &last);
    if (end) {
        *end = text + (last - narrow); /* there are only plain letters in a number */
    }
    return number;
}

template <typename Number> int32_t OL_PC writeNumber(Number number, char *out, uint64_t room, int32_t base) {
    constexpr int32_t decimal = 10;
    constexpr const char *letters = "0123456789abcdefghijklmnopqrstuvwxyz";
    char digits[66];
    size_t used = sizeof digits;
    const bool isNegative = base == decimal && number < 0;
    auto size = static_cast<uint64_t>(number);
    if constexpr (sizeof(Number) == sizeof(uint32_t)) {
        size = static_cast<uint32_t>(number); /* a negative one has only its own bits */
    }
    size = isNegative ? 0 - static_cast<uint64_t>(static_cast<int64_t>(number)) : size;
    digits[--used] = '\0';
    do {
        digits[--used] = letters[size % static_cast<uint64_t>(base)];
        size /= static_cast<uint64_t>(base);
    } while (size != 0);
    if (isNegative) {
        digits[--used] = '-';
    }
    return copySafely<char>(out, room, digits + used);
}

char *OL_PC writeNumberOld(int32_t number, char *out, int32_t base) {
    constexpr uint64_t enough = 34;
    writeNumber(number, out, enough, base);
    return out;
}

/* --- Between both kinds ------------------------------------------------------------------------------------------ */

uint64_t OL_PC narrowText(char *out, const Wide *text, uint64_t size) {
    const size_t length = toNarrow(text, wideLength(text), out, out ? size : 0);
    if (out && length < size) {
        out[length] = '\0';
    }
    return out && length > size ? size : length;
}

uint64_t OL_PC wideText(Wide *out, const char *text, uint64_t size) {
    const size_t length = toWide(text, textLength(text), out, out ? size : 0);
    if (out && length < size) {
        out[length] = 0;
    }
    return out && length > size ? size : length;
}

int32_t OL_PC narrowTextSafely(uint64_t *used, char *out, uint64_t room, const Wide *text, uint64_t /*size*/) {
    const uint64_t length = narrowText(out, text, room);
    if (used) {
        *used = length + 1;
    }
    if (out && room > 0 && length >= room) {
        out[room - 1] = '\0';
    }
    return 0;
}

int32_t OL_PC wideTextSafely(uint64_t *used, Wide *out, uint64_t room, const char *text, uint64_t /*size*/) {
    const uint64_t length = wideText(out, text, room);
    if (used) {
        *used = length + 1;
    }
    if (out && room > 0 && length >= room) {
        out[room - 1] = 0;
    }
    return 0;
}

/* --- Formats --------------------------------------------------------------------------------------------------------
 */

/* What the C library says about the length: see its _CRT_INTERNAL_PRINTF options. */
int32_t lengthAnswer(uint64_t options, int32_t length, uint64_t room, bool isCounted) {
    constexpr uint64_t standard = 2;
    const bool fits = static_cast<uint64_t>(length) < room;
    return fits || isCounted || (options & standard) != 0 ? length : -1;
}

int32_t OL_PC writeList(uint64_t options, char *out, uint64_t room, const char *format, const void * /*language*/,
                        const uint64_t *arguments) {
    const int32_t length = formatText(out, out ? room : 0, format, arguments);
    return lengthAnswer(options, length, room, !out);
}

int32_t OL_PC writeListSafely(uint64_t /*options*/, char *out, uint64_t room, const char *format,
                              const void * /*language*/, const uint64_t *arguments) {
    const int32_t length = formatText(out, room, format, arguments);
    return lengthAnswer(0, length, room, false);
}

int32_t OL_PC writeListPart(uint64_t /*options*/, char *out, uint64_t room, uint64_t most, const char *format,
                            const void * /*language*/, const uint64_t *arguments) {
    const uint64_t used = most < room ? most + 1 : room;
    return lengthAnswer(0, formatText(out, used, format, arguments), used, false);
}

int32_t writeWide(Wide *out, uint64_t room, const Wide *format, const uint64_t *arguments, uint64_t options) {
    constexpr size_t most = 2048;
    auto *const narrow = static_cast<char *>(allocate(most * 2));
    if (!narrow) {
        return -1;
    }
    char *const text = narrow + most;
    const size_t formatLength = toNarrow(format, wideLength(format), narrow, most - 1);
    narrow[formatLength < most ? formatLength : most - 1] = '\0';
    formatText(text, most, narrow, arguments, true);
    const size_t length = toWide(text, textLength(text), out, out && room > 0 ? room - 1 : 0);
    if (out && room > 0) {
        out[length < room ? length : room - 1] = 0;
    }
    release(narrow);
    return lengthAnswer(options, static_cast<int32_t>(length), room, !out);
}

int32_t OL_PC writeWideList(uint64_t options, Wide *out, uint64_t room, const Wide *format, const void * /*language*/,
                            const uint64_t *arguments) {
    return writeWide(out, room, format, arguments, options);
}

int32_t OL_PC writeWideListPart(uint64_t /*options*/, Wide *out, uint64_t room, uint64_t most, const Wide *format,
                                const void * /*language*/, const uint64_t *arguments) {
    return writeWide(out, most < room ? most + 1 : room, format, arguments, 0);
}

/* The arguments of a function that takes any number of them are one after the other. */
#define OL_PC_ARGUMENTS(name, last)                                                                                    \
    __builtin_ms_va_list name##List;                                                                                   \
    __builtin_ms_va_start(name##List, last);                                                                           \
    const auto *const name = reinterpret_cast<const uint64_t *>(name##List);                                           \
    __builtin_ms_va_end(name##List)

int32_t OL_PC writeText(char *out, const char *format, ...) {
    OL_PC_ARGUMENTS(arguments, format);
    return formatText(out, cutsOff, format, arguments);
}

int32_t OL_PC writeTextPart(char *out, uint64_t room, const char *format, ...) {
    OL_PC_ARGUMENTS(arguments, format);
    return formatText(out, room, format, arguments);
}

int32_t OL_PC writeTextList(char *out, const char *format, const uint64_t *arguments) {
    return formatText(out, cutsOff, format, arguments);
}

int32_t OL_PC writeTextListPart(char *out, uint64_t room, const char *format, const uint64_t *arguments) {
    return formatText(out, room, format, arguments);
}

/* --- Reading by a format
 * ------------------------------------------------------------------------------------------------ */

struct Wanted {
    bool isSkipped = false;
    size_t width = SIZE_MAX;
    int32_t size = 4; /* in bytes */
    char kind = '\0';
};

const char *readWanted(const char *at, Wanted &wanted) {
    if (*at == '*') {
        wanted.isSkipped = true;
        at++;
    }
    if (libc::isDigit(*at) != 0) {
        const char *end = at;
        wanted.width = wholeNumber<char, uint32_t>(at, &end, 10);
        at = end;
    }
    for (;; at++) {
        if (*at == 'h') {
            wanted.size = wanted.size == 2 ? 1 : 2;
        } else if (*at == 'l' && at[1] != 'l' && at[-1] != 'l') {
            wanted.size = -4; /* a long number: 8 bytes with a point in it, and 4 without */
        } else if (*at == 'l' || *at == 'z' || *at == 'j' || *at == 't' || *at == 'L') {
            wanted.size = 8;
        } else if (*at == 'I' && at[1] == '6' && at[2] == '4') {
            wanted.size = 8;
            at += 2;
        } else {
            break;
        }
    }
    wanted.kind = *at;
    return *at != '\0' ? at + 1 : at;
}

/* Which letters %[...] takes. */
const char *readSet(const char *at, bool (&isIn)[256]) {
    const bool isInverted = *at == '^';
    at += isInverted ? 1 : 0;
    for (bool &letter : isIn) {
        letter = isInverted;
    }
    for (bool isFirst = true; *at != '\0' && (*at != ']' || isFirst); isFirst = false) {
        const auto from = static_cast<uint8_t>(*at++);
        auto to = from;
        if (*at == '-' && at[1] != ']' && at[1] != '\0') {
            to = static_cast<uint8_t>(at[1]);
            at += 2;
        }
        for (uint32_t letter = from; letter <= to; letter++) {
            isIn[letter] = !isInverted;
        }
    }
    return *at != '\0' ? at + 1 : at;
}

template <bool isSafe> int32_t readText(const char *text, const char *format, const uint64_t *arguments) {
    const char *at = text;
    int32_t found = 0;
    const auto skipSpaces = [&at] {
        while (libc::isSpace(static_cast<uint8_t>(*at)) != 0) {
            at++;
        }
    };
    while (*format != '\0') {
        if (libc::isSpace(static_cast<uint8_t>(*format)) != 0) {
            skipSpaces();
            format++;
            continue;
        }
        if (*format != '%' || format[1] == '%') {
            format += *format == '%' ? 1 : 0;
            if (*at != *format) {
                return found;
            }
            at++;
            format++;
            continue;
        }
        Wanted wanted;
        format = readWanted(format + 1, wanted);
        void *const out = wanted.isSkipped ? nullptr : reinterpret_cast<void *>(*arguments++);
        if (wanted.kind == 'n') {
            *static_cast<int32_t *>(out) = static_cast<int32_t>(at - text);
            continue;
        }
        if (wanted.kind != 'c' && wanted.kind != '[') {
            skipSpaces();
        }
        if (*at == '\0') {
            return found == 0 ? -1 : found;
        }
        if (wanted.kind == 's' || wanted.kind == 'c' || wanted.kind == '[') {
            bool isIn[256] = {};
            if (wanted.kind == '[') {
                format = readSet(format, isIn);
            } else {
                for (int32_t i = 1; i < count(isIn); i++) {
                    isIn[i] = wanted.kind == 'c' || libc::isSpace(i) == 0;
                }
            }
            wanted.width = wanted.kind == 'c' && wanted.width == SIZE_MAX ? 1 : wanted.width;
            size_t room = SIZE_MAX;
            if constexpr (isSafe) {
                room = wanted.isSkipped ? SIZE_MAX : static_cast<uint32_t>(*arguments++);
            }
            size_t length = 0;
            while (length < wanted.width && at[length] != '\0' && isIn[static_cast<uint8_t>(at[length])]) {
                length++;
            }
            if (length == 0 || length + (wanted.kind == 'c' ? 0 : 1) > room) {
                return found;
            }
            if (out) {
                __builtin_memcpy(out, at, length);
                if (wanted.kind != 'c') {
                    static_cast<char *>(out)[length] = '\0';
                }
            }
            at += length;
        } else {
            char number[64]; /* no more than its width */
            copyText(number, sizeof number, at,
                     lengthUpTo(at, wanted.width < sizeof number ? wanted.width : sizeof number - 1));
            const char *end = number;
            if (libc::findChar("fFeEgGa", wanted.kind)) {
                const double value = longNumber(number, &end);
                const auto small = static_cast<float>(value);
                if (out && end != number) {
                    const bool isLong = wanted.size < 0 || wanted.size == 8;
                    __builtin_memcpy(out, isLong ? static_cast<const void *>(&value) : &small, isLong ? 8 : 4);
                }
            } else {
                constexpr int32_t decimal = 10;
                constexpr int32_t hexadecimal = 16;
                const bool isHex = wanted.kind == 'x' || wanted.kind == 'X' || wanted.kind == 'p';
                bool isNegative = false;
                bool isLarge = false;
                uint64_t value = readWhole<char>(number, &end, wanted.kind == 'i' ? 0 : (isHex ? hexadecimal : decimal),
                                                 isNegative, isLarge);
                value = isNegative ? 0 - value : value;
                if (out && end != number) {
                    const int32_t size = wanted.kind == 'p' ? 8 : (wanted.size < 0 ? 4 : wanted.size);
                    __builtin_memcpy(out, &value, static_cast<size_t>(size));
                }
            }
            if (end == number) {
                return found;
            }
            at += end - number;
        }
        found += wanted.isSkipped ? 0 : 1;
    }
    return found;
}

int32_t OL_PC readList(uint64_t options, const char *text, uint64_t /*size*/, const char *format,
                       const void * /*language*/, const uint64_t *arguments) {
    constexpr uint64_t safe = 1;
    return (options & safe) != 0 ? readText<true>(text, format, arguments) : readText<false>(text, format, arguments);
}

int32_t OL_PC readTextBy(const char *text, const char *format, ...) {
    OL_PC_ARGUMENTS(arguments, format);
    return readText<false>(text, format, arguments);
}

/* --- Files
 * ------------------------------------------------------------------------------------------------------------------ */

/* What would go to a window with text goes to the log. */
constexpr int32_t standardCount = 3;
uint8_t standard[standardCount];

bool isStandard(const void *file) {
    const auto place = reinterpret_cast<uint64_t>(file);
    const auto first = reinterpret_cast<uint64_t>(&standard[0]);
    return !file || (place >= first && place < first + sizeof standard);
}

void *OL_PC standardFile(uint32_t which) {
    return &standard[which < static_cast<uint32_t>(standardCount) ? which : 0];
}

File *OL_PC open(const char *path, const char *mode) {
    const bool isRead = *mode == 'r';
    const bool isMore = libc::findChar(mode, '+') != nullptr;
    return openFile(path, !isRead || isMore, *mode == 'w', *mode == 'a');
}

File *OL_PC openWide(const Wide *path, const Wide *mode) {
    char narrow[260];
    char narrowMode[8];
    copyNarrow(narrow, path);
    copyNarrow(narrowMode, mode);
    return open(narrow, narrowMode);
}

File *OL_PC openShared(const char *path, const char *mode, int32_t /*sharing*/) {
    return open(path, mode);
}

constexpr int32_t isNotThere = 2;

int32_t OL_PC openSafely(File **out, const char *path, const char *mode) {
    *out = open(path, mode);
    return *out ? 0 : isNotThere;
}

int32_t OL_PC openWideSafely(File **out, const Wide *path, const Wide *mode) {
    *out = openWide(path, mode);
    return *out ? 0 : isNotThere;
}

int32_t OL_PC close(File *file) {
    if (!isStandard(file)) {
        closeFile(file);
    }
    return 0;
}

uint64_t OL_PC read(void *out, uint64_t size, uint64_t count, File *file) {
    return isStandard(file) || size == 0 ? 0 : readFrom(*file, out, size * count) / size;
}

uint64_t OL_PC write(const void *bytes, uint64_t size, uint64_t count, File *file) {
    if (isStandard(file)) {
        char line[160];
        copyText(line, sizeof line, static_cast<const char *>(bytes), size * count);
        logForMod(line);
        return count;
    }
    return size == 0 ? 0 : writeTo(*file, bytes, size * count) / size;
}

constexpr int32_t endOfFile = -1;

int32_t OL_PC readLetter(File *file) {
    uint8_t letter = 0;
    return !isStandard(file) && readFrom(*file, &letter, 1) == 1 ? letter : endOfFile;
}

int32_t OL_PC writeLetter(int32_t letter, File *file) {
    const auto byte = static_cast<char>(letter);
    return isStandard(file) || writeTo(*file, &byte, 1) == 1 ? letter : endOfFile;
}

char *OL_PC readLine(char *out, int32_t size, File *file) {
    int32_t used = 0;
    while (used < size - 1) {
        const int32_t letter = readLetter(file);
        if (letter == endOfFile) {
            break;
        }
        if (letter == '\r') { /* files with text have them at the end of each line */
            continue;
        }
        out[used++] = static_cast<char>(letter);
        if (letter == '\n') {
            break;
        }
    }
    if (used == 0) {
        return nullptr;
    }
    out[used] = '\0';
    return out;
}

int32_t OL_PC writeLine(const char *text, File *file) {
    write(text, 1, textLength(text), file);
    return 0;
}

int32_t OL_PC putLine(const char *text) {
    logForMod(text);
    return 0;
}

int32_t OL_PC move(File *file, int32_t distance, int32_t from) {
    return !isStandard(file) && moveIn(*file, distance, from) >= 0 ? 0 : -1;
}

int32_t OL_PC moveFar(File *file, int64_t distance, int32_t from) {
    return !isStandard(file) && moveIn(*file, distance, from) >= 0 ? 0 : -1;
}

int64_t OL_PC place(File *file) {
    return isStandard(file) ? -1 : moveIn(*file, 0, 1);
}

int32_t OL_PC isAtFileEnd(const File *file) {
    return !isStandard(file) && isAtEnd(*file) ? 1 : 0;
}

int32_t writeFormatted(File *file, const char *format, const uint64_t *arguments) {
    const int32_t length = formatText(nullptr, 0, format, arguments);
    auto *const text = static_cast<char *>(allocate(static_cast<size_t>(length) + 1));
    if (!text) {
        return -1;
    }
    formatText(text, static_cast<size_t>(length) + 1, format, arguments);
    write(text, 1, static_cast<uint64_t>(length), file);
    release(text);
    return length;
}

int32_t OL_PC writeListToFile(uint64_t /*options*/, File *file, const char *format, const void * /*language*/,
                              const uint64_t *arguments) {
    return writeFormatted(file, format, arguments);
}

int32_t OL_PC writeTextToFile(File *file, const char *format, ...) {
    OL_PC_ARGUMENTS(arguments, format);
    return writeFormatted(file, format, arguments);
}

int32_t OL_PC writeTextOut(const char *format, ...) {
    OL_PC_ARGUMENTS(arguments, format);
    return writeFormatted(nullptr, format, arguments);
}

/* --- Order
 * ----------------------------------------------------------------------------------------------------------------------
 */

using Compare = int32_t OL_PC(const void *a, const void *b);

void OL_PC sort(uint8_t *all, uint64_t count, uint64_t size, Compare *compare) {
    const auto swap = [&](uint64_t a, uint64_t b) {
        for (uint64_t i = 0; i < size; i++) {
            const uint8_t byte = all[(a * size) + i];
            all[(a * size) + i] = all[(b * size) + i];
            all[(b * size) + i] = byte;
        }
    };
    const auto sink = [&](uint64_t from, uint64_t end) {
        for (uint64_t child = (from * 2) + 1; child < end; child = (from * 2) + 1) {
            if (child + 1 < end && compare(all + (child * size), all + ((child + 1) * size)) < 0) {
                child++;
            }
            if (compare(all + (from * size), all + (child * size)) >= 0) {
                return;
            }
            swap(from, child);
            from = child;
        }
    };
    for (uint64_t i = count / 2; i > 0; i--) {
        sink(i - 1, count);
    }
    for (uint64_t end = count; end > 1; end--) {
        swap(0, end - 1);
        sink(0, end - 1);
    }
}

const void *OL_PC findSorted(const void *key, const uint8_t *all, uint64_t count, uint64_t size, Compare *compare) {
    uint64_t first = 0;
    while (first < count) {
        const uint64_t middle = first + ((count - first) / 2);
        const uint8_t *const at = all + (middle * size);
        const int32_t order = compare(key, at);
        if (order == 0) {
            return at;
        }
        if (order < 0) {
            count = middle;
        } else {
            first = middle + 1;
        }
    }
    return nullptr;
}

/* --- Chance and time
 * ---------------------------------------------------------------------------------------------------------------- */

uint32_t lastRandom = 1;

void OL_PC startRandom(uint32_t start) {
    lastRandom = start;
}

/* The numbers that Windows gives, for mods that count on them. */
int32_t OL_PC nextRandom() {
    constexpr uint32_t most = 0x7fff;
    lastRandom = (lastRandom * 214013U) + 2531011U;
    return static_cast<int32_t>((lastRandom >> 16U) & most);
}

int32_t OL_PC trueRandom(uint32_t *out) {
    *out = static_cast<uint32_t>(clockMicroseconds() * 2654435761U) ^ static_cast<uint32_t>(nextRandom());
    return 0;
}

uint32_t OL_PC cppRandom() {
    uint32_t number = 0;
    trueRandom(&number);
    return number;
}

int32_t OL_PC clockTicks() {
    constexpr uint64_t perMillisecond = 1000;
    return static_cast<int32_t>(clockMicroseconds() / perMillisecond);
}

int64_t OL_PC timeOfDay(int64_t *out) {
    const int64_t time = timeNow();
    if (out) {
        *out = time;
    }
    return time;
}

struct CDate {
    int32_t second;
    int32_t minute;
    int32_t hour;
    int32_t day;
    int32_t month; /* from 0 */
    int32_t year;  /* since 1900 */
    int32_t dayOfWeek;
    int32_t dayOfYear;
    int32_t isSummerTime;
};

int32_t OL_PC splitTimeSafely(CDate *out, const int64_t *time) {
    constexpr int32_t firstYear = 1900;
    const Date date = dateOf(*time);
    *out = {.second = date.second,
            .minute = date.minute,
            .hour = date.hour,
            .day = date.day,
            .month = date.month - 1,
            .year = date.year - firstYear,
            .dayOfWeek = date.dayOfWeek,
            .dayOfYear = date.dayOfYear,
            .isSummerTime = 0};
    return 0;
}

CDate *OL_PC splitTime(const int64_t *time) {
    static CDate date;
    splitTimeSafely(&date, time);
    return &date;
}

uint64_t OL_PC writeTime(char *out, uint64_t room, const char *format, const CDate *date) {
    constexpr int32_t firstYear = 1900;
    TextWriter text(out, room);
    const auto two = [&text](int32_t number) {
        constexpr int32_t ten = 10;
        text.append(static_cast<char>('0' + (number / ten % ten)), static_cast<char>('0' + (number % ten)));
    };
    for (; *format != '\0'; format++) {
        if (*format != '%') {
            text.append(*format);
            continue;
        }
        switch (*++format) {
        case 'Y':
            text.append(date->year + firstYear);
            break;
        case 'y':
            two(date->year);
            break;
        case 'm':
            two(date->month + 1);
            break;
        case 'd':
            two(date->day);
            break;
        case 'H':
            two(date->hour);
            break;
        case 'M':
            two(date->minute);
            break;
        case 'S':
            two(date->second);
            break;
        case 'F':
            text.append(date->year + firstYear, '-');
            two(date->month + 1);
            text.append('-');
            two(date->day);
            break;
        case 'T':
        case 'X':
            two(date->hour);
            text.append(':');
            two(date->minute);
            text.append(':');
            two(date->second);
            break;
        case '\0':
            return text.length();
        default:
            text.append(*format);
        }
    }
    return text.length();
}

/* --- The start and the end of a program
 * -------------------------------------------------------------------------------------------------- */

using Start = void OL_PC();
using StartWithAnswer = int32_t OL_PC();

void OL_PC runAll(Start *const *first, Start *const *last) {
    for (; first < last; first++) {
        if (*first) {
            (*first)();
        }
    }
}

int32_t OL_PC runAllWithAnswer(StartWithAnswer *const *first, StartWithAnswer *const *last) {
    for (; first < last; first++) {
        const int32_t answer = *first ? (*first)() : 0;
        if (answer != 0) {
            return answer;
        }
    }
    return 0;
}

/* Everything that a mod has goes with it, so nothing has to run at its end. */
const void *OL_PC keepForEnd(const void *work) {
    return work;
}

void OL_PC endProgram() {
    failPcMod("It ended itself");
}

void OL_PC throwProblem() {
    failPcMod("It threw a C++ exception, which does not work here");
}

int32_t *OL_PC errorPlace() {
    return reinterpret_cast<int32_t *>(&callingMod().block->rest[sizeof(ThreadBlock::rest) - sizeof(uint64_t)]);
}

int32_t OL_PC setError(int32_t error) {
    *errorPlace() = error;
    return 0;
}

const char *OL_PC describeError(int32_t /*error*/) {
    return "error";
}

/* What std::exception keeps: a text, and whether it is its own. */
struct ExceptionData {
    const char *text;
    bool isOwn;
};

void OL_PC copyException(const ExceptionData *from, ExceptionData *to) {
    to->isOwn = from->isOwn && from->text;
    to->text = to->isOwn ? duplicate(from->text) : from->text;
}

void OL_PC destroyException(ExceptionData *data) {
    if (data->isOwn) {
        release(const_cast<char *>(data->text));
    }
    *data = {};
}

/* Where the text of a C++ exception would be. */
void **OL_PC currentException() {
    static void *none;
    none = nullptr;
    return &none;
}

const uint16_t *OL_PC letterKinds() {
    static uint16_t kinds[257]; /* the first is for the end of a file */
    if (kinds[1 + ' '] == 0) {
        for (int c = 0; c < 0x80; c++) {
            const auto when = [](int is, uint32_t kind) { return is != 0 ? kind : 0U; };
            kinds[c + 1] = static_cast<uint16_t>(when(libc::isUpper(c), 1) | when(libc::isLower(c), 2) |
                                                 when(libc::isDigit(c), 4) | when(libc::isSpace(c), 8) |
                                                 when(libc::isPunct(c), 0x10) | when(libc::isControl(c), 0x20) |
                                                 when(c == ' ' ? 1 : 0, 0x40) | when(libc::isHexDigit(c), 0x80));
        }
    }
    return &kinds[1];
}

const char *OL_PC setLanguage(int32_t /*what*/, const char * /*name*/) {
    return "C";
}

int32_t OL_PC sizeOfLetter() {
    return 1;
}

/* What a program for text needs to know about the language. */
struct Language {
    const char *decimalPoint;
    const char *others[9];
    char numbers[8];
    const Wide *wideDecimalPoint;
    const Wide *wideOthers[7];
};

const Language *OL_PC language() {
    static constexpr const char *none = "";
    static constexpr const Wide *wideNone = u"";
    static const Language plain = {
        .decimalPoint = ".",
        .others = {none, none, none, none, none, none, none, none, none},
        .numbers = {127, 127, 127, 127, 127, 127, 127, 127},
        .wideDecimalPoint = u".",
        .wideOthers = {wideNone, wideNone, wideNone, wideNone, wideNone, wideNone, wideNone}};
    return &plain;
}

int32_t OL_PC absolute(int32_t value) {
    return value < 0 ? -value : value;
}

int64_t OL_PC absoluteLong(int64_t value) {
    return value < 0 ? -value : value;
}

} // namespace

/* Each is there for both kinds of text. */
#define OL_PC_BOTH(narrow, wide, work) OL_PC_ENTRY(narrow, work<char>), OL_PC_ENTRY(wide, work<Wide>)

namespace {

void OL_PC moveToStart(File *file) {
    move(file, 0, 0);
}

int32_t OL_PC copyOfVariable(char **out, uint64_t *size, const char * /*name*/) {
    if (out) {
        *out = nullptr;
    }
    if (size) {
        *size = 0;
    }
    return 0;
}

int32_t OL_PC answerMinusOne() {
    return -1;
}

int32_t OL_PC currentProcess() {
    return static_cast<int32_t>(callingMod().block->processId);
}

double OL_PC timeBetween(int64_t end, int64_t start) {
    return static_cast<double>(end - start);
}

} // namespace

List<const PcFunction> cFunctions() {
    static const PcFunction all[] = {
        OL_PC_ENTRY("malloc", take),
        OL_PC_ENTRY("_malloc_base", take),
        OL_PC_ENTRY("calloc", takeEmpty),
        OL_PC_ENTRY("_calloc_base", takeEmpty),
        OL_PC_ENTRY("realloc", change),
        OL_PC_ENTRY("free", give),
        OL_PC_ENTRY("_free_base", give),
        OL_PC_ENTRY("_msize", sizeOfMemory),
        OL_PC_ENTRY("_aligned_malloc", takeAligned),
        OL_PC_ENTRY("_aligned_free", giveAligned),
        OL_PC_ENTRY("_callnewh", answerNo),
        OL_PC_ENTRY("_set_new_mode", answerNo),
        OL_PC_ENTRY("??2@YAPEAX_K@Z", takeForCpp),
        OL_PC_ENTRY("??_U@YAPEAX_K@Z", takeForCpp),
        OL_PC_ENTRY("??3@YAXPEAX@Z", give),
        OL_PC_ENTRY("??3@YAXPEAX_K@Z", give),
        OL_PC_ENTRY("??_V@YAXPEAX@Z", give),
        OL_PC_ENTRY("??_V@YAXPEAX_K@Z", give),
        OL_PC_ENTRY("memcpy", copyMemory),
        OL_PC_ENTRY("memmove", moveMemory),
        OL_PC_ENTRY("RtlCopyMemory", moveMemory),
        OL_PC_ENTRY("RtlMoveMemory", moveMemory),
        OL_PC_ENTRY("memcpy_s", copyMemorySafely),
        OL_PC_ENTRY("memmove_s", copyMemorySafely),
        OL_PC_ENTRY("memset", fillMemory),
        OL_PC_ENTRY("memcmp", compareMemory),
        OL_PC_ENTRY("memchr", findInMemory),

        OL_PC_BOTH("strlen", "wcslen", lengthOf),
        OL_PC_BOTH("strnlen", "wcsnlen", lengthUpTo),
        OL_PC_BOTH("strcpy", "wcscpy", copyAll),
        OL_PC_BOTH("strncpy", "wcsncpy", copyPart),
        OL_PC_BOTH("strcat", "wcscat", addAll),
        OL_PC_BOTH("strncat", "wcsncat", addPart),
        OL_PC_BOTH("strcpy_s", "wcscpy_s", copySafely),
        OL_PC_BOTH("strncpy_s", "wcsncpy_s", copyPartSafely),
        OL_PC_BOTH("strcat_s", "wcscat_s", addSafely),
        OL_PC_BOTH("strncat_s", "wcsncat_s", addPartSafely),
        OL_PC_BOTH("strchr", "wcschr", findFirst),
        OL_PC_BOTH("strrchr", "wcsrchr", findLast),
        OL_PC_BOTH("strstr", "wcsstr", findPart),
        OL_PC_BOTH("strpbrk", "wcspbrk", findAnyOf),
        OL_PC_BOTH("strtok_s", "wcstok_s", nextWord),
        OL_PC_BOTH("strtok", "wcstok", nextWordOld),
        OL_PC_BOTH("_strdup", "_wcsdup", duplicate),
        OL_PC_BOTH("strdup", "wcsdup", duplicate),
        OL_PC_ENTRY("strspn", (countLetters<char, true>)),
        OL_PC_ENTRY("strcspn", (countLetters<char, false>)),
        OL_PC_ENTRY("wcsspn", (countLetters<Wide, true>)),
        OL_PC_ENTRY("wcscspn", (countLetters<Wide, false>)),
        OL_PC_ENTRY("strcmp", (compareAll<char, true>)),
        OL_PC_ENTRY("strcoll", (compareAll<char, true>)),
        OL_PC_ENTRY("wcscmp", (compareAll<Wide, true>)),
        OL_PC_ENTRY("strncmp", (comparePart<char, true>)),
        OL_PC_ENTRY("wcsncmp", (comparePart<Wide, true>)),
        OL_PC_ENTRY("_stricmp", (compareAll<char, false>)),
        OL_PC_ENTRY("_strcmpi", (compareAll<char, false>)),
        OL_PC_ENTRY("lstrcmpiA", (compareAll<char, false>)),
        OL_PC_ENTRY("lstrcmpA", (compareAll<char, true>)),
        OL_PC_ENTRY("_wcsicmp", (compareAll<Wide, false>)),
        OL_PC_ENTRY("lstrcmpiW", (compareAll<Wide, false>)),
        OL_PC_ENTRY("_strnicmp", (comparePart<char, false>)),
        OL_PC_ENTRY("_wcsnicmp", (comparePart<Wide, false>)),
        OL_PC_ENTRY("_strlwr", (changeLetters<char, false>)),
        OL_PC_ENTRY("_strupr", (changeLetters<char, true>)),
        OL_PC_ENTRY("_wcslwr", (changeLetters<Wide, false>)),

        OL_PC_ENTRY("isalpha", letter<libc::isLetter>),
        OL_PC_ENTRY("isdigit", letter<libc::isDigit>),
        OL_PC_ENTRY("isxdigit", letter<libc::isHexDigit>),
        OL_PC_ENTRY("isalnum", letter<libc::isAlnum>),
        OL_PC_ENTRY("isspace", letter<libc::isSpace>),
        OL_PC_ENTRY("isupper", letter<libc::isUpper>),
        OL_PC_ENTRY("islower", letter<libc::isLower>),
        OL_PC_ENTRY("ispunct", letter<libc::isPunct>),
        OL_PC_ENTRY("isgraph", letter<libc::isGraph>),
        OL_PC_ENTRY("isprint", letter<isPrintable>),
        OL_PC_ENTRY("iscntrl", letter<libc::isControl>),
        OL_PC_ENTRY("iswalpha", letter<libc::isLetter>),
        OL_PC_ENTRY("iswdigit", letter<libc::isDigit>),
        OL_PC_ENTRY("iswspace", letter<libc::isSpace>),
        OL_PC_ENTRY("tolower", changed<libc::toLower>),
        OL_PC_ENTRY("toupper", changed<libc::toUpper>),
        OL_PC_ENTRY("towlower", changed<libc::toLower>),
        OL_PC_ENTRY("towupper", changed<libc::toUpper>),

        OL_PC_ENTRY("atoi", (plainNumber<char, int32_t>)),
        OL_PC_ENTRY("atol", (plainNumber<char, int32_t>)),
        OL_PC_ENTRY("atoll", (plainNumber<char, int64_t>)),
        OL_PC_ENTRY("_atoi64", (plainNumber<char, int64_t>)),
        OL_PC_ENTRY("_wtoi", (plainNumber<Wide, int32_t>)),
        OL_PC_ENTRY("strtol", (wholeNumber<char, int32_t>)),
        OL_PC_ENTRY("strtoul", (wholeNumber<char, uint32_t>)),
        OL_PC_ENTRY("strtoll", (wholeNumber<char, int64_t>)),
        OL_PC_ENTRY("_strtoi64", (wholeNumber<char, int64_t>)),
        OL_PC_ENTRY("strtoull", (wholeNumber<char, uint64_t>)),
        OL_PC_ENTRY("_strtoui64", (wholeNumber<char, uint64_t>)),
        OL_PC_ENTRY("wcstol", (wholeNumber<Wide, int32_t>)),
        OL_PC_ENTRY("wcstoul", (wholeNumber<Wide, uint32_t>)),
        OL_PC_ENTRY("wcstoll", (wholeNumber<Wide, int64_t>)),
        OL_PC_ENTRY("wcstoull", (wholeNumber<Wide, uint64_t>)),
        OL_PC_ENTRY("strtod", longNumber),
        OL_PC_ENTRY("strtof", shortNumber),
        OL_PC_ENTRY("wcstod", wideNumber),
        OL_PC_ENTRY("atof", plainLongNumber),
        OL_PC_ENTRY("_itoa_s", writeNumber<int32_t>),
        OL_PC_ENTRY("_ltoa_s", writeNumber<int32_t>),
        OL_PC_ENTRY("_i64toa_s", writeNumber<int64_t>),
        OL_PC_ENTRY("_itoa", writeNumberOld),
        OL_PC_ENTRY("mbstowcs", wideText),
        OL_PC_ENTRY("wcstombs", narrowText),
        OL_PC_ENTRY("mbstowcs_s", wideTextSafely),
        OL_PC_ENTRY("wcstombs_s", narrowTextSafely),

        OL_PC_ENTRY("__stdio_common_vsprintf", writeList),
        OL_PC_ENTRY("__stdio_common_vsprintf_s", writeListSafely),
        OL_PC_ENTRY("__stdio_common_vsnprintf_s", writeListPart),
        OL_PC_ENTRY("__stdio_common_vswprintf", writeWideList),
        OL_PC_ENTRY("__stdio_common_vswprintf_s", writeWideList),
        OL_PC_ENTRY("__stdio_common_vsnwprintf_s", writeWideListPart),
        OL_PC_ENTRY("__stdio_common_vfprintf", writeListToFile),
        OL_PC_ENTRY("__stdio_common_vfprintf_s", writeListToFile),
        OL_PC_ENTRY("__stdio_common_vsscanf", readList),
        OL_PC_ENTRY("sprintf", writeText),
        OL_PC_ENTRY("wsprintfA", writeText),
        OL_PC_ENTRY("sprintf_s", writeTextPart),
        OL_PC_ENTRY("_snprintf", writeTextPart),
        OL_PC_ENTRY("snprintf", writeTextPart),
        OL_PC_ENTRY("vsprintf", writeTextList),
        OL_PC_ENTRY("vsnprintf", writeTextListPart),
        OL_PC_ENTRY("_vsnprintf", writeTextListPart),
        OL_PC_ENTRY("vsprintf_s", writeTextListPart),
        OL_PC_ENTRY("sscanf", readTextBy),
        OL_PC_ENTRY("fprintf", writeTextToFile),
        OL_PC_ENTRY("printf", writeTextOut),

        OL_PC_ENTRY("__acrt_iob_func", standardFile),
        OL_PC_ENTRY("fopen", open),
        OL_PC_ENTRY("_fsopen", openShared),
        OL_PC_ENTRY("_wfopen", openWide),
        OL_PC_ENTRY("fopen_s", openSafely),
        OL_PC_ENTRY("_wfopen_s", openWideSafely),
        OL_PC_ENTRY("fclose", close),
        OL_PC_ENTRY("fread", read),
        OL_PC_ENTRY("fwrite", write),
        OL_PC_ENTRY("fgetc", readLetter),
        OL_PC_ENTRY("getc", readLetter),
        OL_PC_ENTRY("fputc", writeLetter),
        OL_PC_ENTRY("putc", writeLetter),
        OL_PC_ENTRY("fgets", readLine),
        OL_PC_ENTRY("fputs", writeLine),
        OL_PC_ENTRY("puts", putLine),
        OL_PC_ENTRY("fseek", move),
        OL_PC_ENTRY("rewind", moveToStart),
        OL_PC_ENTRY("_fseeki64", moveFar),
        OL_PC_ENTRY("ftell", place),
        OL_PC_ENTRY("_ftelli64", place),
        OL_PC_ENTRY("feof", isAtFileEnd),
        OL_PC_ENTRY("ferror", answerNo),
        OL_PC_ENTRY("clearerr", answerNo),
        OL_PC_ENTRY("fflush", answerNo),
        OL_PC_ENTRY("setvbuf", answerNo),
        OL_PC_ENTRY("freopen_s", answerYes),

        OL_PC_ENTRY("qsort", sort),
        OL_PC_ENTRY("bsearch", findSorted),
        OL_PC_ENTRY("abs", absolute),
        OL_PC_ENTRY("labs", absolute),
        OL_PC_ENTRY("llabs", absoluteLong),
        OL_PC_ENTRY("srand", startRandom),
        OL_PC_ENTRY("rand", nextRandom),
        OL_PC_ENTRY("rand_s", trueRandom),
        OL_PC_ENTRY("?_Random_device@std@@YAIXZ", cppRandom),
        OL_PC_ENTRY("clock", clockTicks),
        OL_PC_ENTRY("_time64", timeOfDay),
        OL_PC_ENTRY("time", timeOfDay),
        OL_PC_ENTRY("_localtime64", splitTime),
        OL_PC_ENTRY("_gmtime64", splitTime),
        OL_PC_ENTRY("_localtime64_s", splitTimeSafely),
        OL_PC_ENTRY("_gmtime64_s", splitTimeSafely),
        OL_PC_ENTRY("strftime", writeTime),

        OL_PC_ENTRY("_initterm", runAll),
        OL_PC_ENTRY("_initterm_e", runAllWithAnswer),
        OL_PC_ENTRY("atexit", answerNo),
        OL_PC_ENTRY("_crt_atexit", answerNo),
        OL_PC_ENTRY("_crt_at_quick_exit", answerNo),
        OL_PC_ENTRY("_onexit", keepForEnd),
        OL_PC_ENTRY("__dllonexit", keepForEnd),
        OL_PC_ENTRY("_initialize_onexit_table", answerNo),
        OL_PC_ENTRY("_register_onexit_function", answerNo),
        OL_PC_ENTRY("_execute_onexit_table", answerNo),
        OL_PC_ENTRY("_register_thread_local_exe_atexit_callback", answerNo),
        OL_PC_ENTRY("_cexit", answerNo),
        OL_PC_ENTRY("_c_exit", answerNo),
        OL_PC_ENTRY("_configure_narrow_argv", answerNo),
        OL_PC_ENTRY("_initialize_narrow_environment", answerNo),
        OL_PC_ENTRY("_configure_wide_argv", answerNo),
        OL_PC_ENTRY("_initialize_wide_environment", answerNo),
        OL_PC_ENTRY("_seh_filter_dll", answerNo),
        OL_PC_ENTRY("_seh_filter_exe", answerNo),
        OL_PC_ENTRY("_configthreadlocale", answerNo),
        OL_PC_ENTRY("_lock", answerNo),
        OL_PC_ENTRY("_unlock", answerNo),
        OL_PC_ENTRY("_lock_file", answerNo),
        OL_PC_ENTRY("_unlock_file", answerNo),
        OL_PC_ENTRY("_set_invalid_parameter_handler", answerNo),
        OL_PC_ENTRY("_set_error_mode", answerNo),
        OL_PC_ENTRY("signal", answerNo),
        OL_PC_ENTRY("getenv", answerNo),
        OL_PC_ENTRY("_dupenv_s", copyOfVariable),
        OL_PC_ENTRY("_access", answerMinusOne),
        OL_PC_ENTRY("_waccess", answerMinusOne),
        OL_PC_ENTRY("remove", answerMinusOne),
        OL_PC_ENTRY("rename", answerMinusOne),
        OL_PC_ENTRY("_stat64", answerMinusOne),
        OL_PC_ENTRY("_stat64i32", answerMinusOne),
        OL_PC_ENTRY("_wstat64i32", answerMinusOne),
        OL_PC_ENTRY("_mkdir", answerMinusOne),
        OL_PC_ENTRY("_getpid", currentProcess),
        OL_PC_ENTRY("difftime", timeBetween),
        OL_PC_ENTRY("_difftime64", timeBetween),
        OL_PC_ENTRY("system", answerNo),
        OL_PC_ENTRY("__std_type_info_destroy_list", answerNo),
        OL_PC_ENTRY("__C_specific_handler", answerYes),
        OL_PC_ENTRY("__CxxFrameHandler3", answerYes),
        OL_PC_ENTRY("__CxxFrameHandler4", answerYes),
        OL_PC_ENTRY("__GSHandlerCheck", answerYes),
        OL_PC_ENTRY("__vcrt_InitializeCriticalSectionEx", answerYes),
        OL_PC_ENTRY("__vcrt_LoadLibraryExW", answerNo),
        OL_PC_ENTRY("__std_exception_copy", copyException),
        OL_PC_ENTRY("__std_exception_destroy", destroyException),
        OL_PC_ENTRY("__std_terminate", throwProblem),
        OL_PC_ENTRY("__current_exception", currentException),
        OL_PC_ENTRY("__current_exception_context", currentException),
        OL_PC_ENTRY("?_Xlength_error@std@@YAXPEBD@Z", throwProblem),
        OL_PC_ENTRY("?_Xout_of_range@std@@YAXPEBD@Z", throwProblem),
        OL_PC_ENTRY("?_Xinvalid_argument@std@@YAXPEBD@Z", throwProblem),
        OL_PC_ENTRY("?_Xbad_alloc@std@@YAXXZ", throwProblem),
        OL_PC_ENTRY("?_Xbad_function_call@std@@YAXXZ", throwProblem),
        OL_PC_ENTRY("?_Throw_Cpp_error@std@@YAXH@Z", throwProblem),
        OL_PC_ENTRY("?_Throw_C_error@std@@YAXH@Z", throwProblem),
        OL_PC_ENTRY("?uncaught_exceptions@std@@YAHXZ", answerNo),
        OL_PC_ENTRY("terminate", throwProblem),
        OL_PC_ENTRY("_purecall", endProgram),
        OL_PC_ENTRY("abort", endProgram),
        OL_PC_ENTRY("exit", endProgram),
        OL_PC_ENTRY("_exit", endProgram),
        OL_PC_ENTRY("quick_exit", endProgram),
        OL_PC_ENTRY("_invalid_parameter_noinfo", answerNo),
        OL_PC_ENTRY("_invalid_parameter_noinfo_noreturn", endProgram),
        OL_PC_ENTRY("_errno", errorPlace),
        OL_PC_ENTRY("_set_errno", setError),
        OL_PC_ENTRY("strerror", describeError),
        OL_PC_ENTRY("__pctype_func", letterKinds),
        OL_PC_ENTRY("___mb_cur_max_func", sizeOfLetter),
        OL_PC_ENTRY("___lc_codepage_func", answerNo),
        OL_PC_ENTRY("___lc_locale_name_func", answerNo),
        OL_PC_ENTRY("setlocale", setLanguage),
        OL_PC_ENTRY("localeconv", language),
    };
    return all;
}

} // namespace ol::pc
