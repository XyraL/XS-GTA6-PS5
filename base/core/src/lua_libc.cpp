#include "core/lua_libc.hpp"

namespace ol::libc {

/* --- Memory and text --------------------------------------------------------------------------- */

int compareBytes(const void *a, const void *b, size_t size) {
    const auto *x = static_cast<const uint8_t *>(a);
    const auto *y = static_cast<const uint8_t *>(b);
    for (size_t i = 0; i < size; i++) {
        if (x[i] != y[i]) {
            return x[i] - y[i];
        }
    }
    return 0;
}

const void *findByte(const void *bytes, int byte, size_t size) {
    const auto *at = static_cast<const uint8_t *>(bytes);
    for (size_t i = 0; i < size; i++) {
        if (at[i] == static_cast<uint8_t>(byte)) {
            return at + i;
        }
    }
    return nullptr;
}

size_t length(const char *text) {
    size_t size = 0;
    while (text[size] != '\0') {
        size++;
    }
    return size;
}

char *copy(char *out, const char *text) {
    size_t i = 0;
    do {
        out[i] = text[i];
    } while (text[i++] != '\0');
    return out;
}

int compare(const char *a, const char *b) {
    return compareStart(a, b, SIZE_MAX);
}

int compareStart(const char *a, const char *b, size_t size) {
    for (size_t i = 0; i < size; i++) {
        if (a[i] != b[i]) {
            return static_cast<uint8_t>(a[i]) - static_cast<uint8_t>(b[i]);
        }
        if (a[i] == '\0') {
            break;
        }
    }
    return 0;
}

const char *findChar(const char *text, int character) {
    for (;; text++) {
        if (*text == static_cast<char>(character)) {
            return text;
        }
        if (*text == '\0') {
            return nullptr;
        }
    }
}

const char *findAny(const char *text, const char *characters) {
    for (; *text != '\0'; text++) {
        if (findChar(characters, *text)) {
            return text;
        }
    }
    return nullptr;
}

const char *findText(const char *text, const char *part) {
    const size_t size = length(part);
    for (;; text++) {
        if (compareStart(text, part, size) == 0) {
            return text;
        }
        if (*text == '\0') {
            return nullptr;
        }
    }
}

size_t lengthOf(const char *text, const char *characters) {
    size_t size = 0;
    while (text[size] != '\0' && findChar(characters, text[size])) {
        size++;
    }
    return size;
}

/* --- Letters ----------------------------------------------------------------------------------- */

namespace {

int isBetween(int c, int first, int last) {
    return c >= first && c <= last ? 1 : 0;
}

} // namespace

int isControl(int c) {
    constexpr int deleteCode = 127;
    return isBetween(c, 0, ' ' - 1) | (c == deleteCode ? 1 : 0);
}

int isDigit(int c) {
    return isBetween(c, '0', '9');
}

int isHexDigit(int c) {
    return isDigit(c) | isBetween(c, 'a', 'f') | isBetween(c, 'A', 'F');
}

int isLower(int c) {
    return isBetween(c, 'a', 'z');
}

int isUpper(int c) {
    return isBetween(c, 'A', 'Z');
}

int isLetter(int c) {
    return isLower(c) | isUpper(c);
}

int isAlnum(int c) {
    return isLetter(c) | isDigit(c);
}

int isSpace(int c) {
    return isBetween(c, '\t', '\r') | (c == ' ' ? 1 : 0);
}

int isGraph(int c) {
    return isBetween(c, '!', '~');
}

int isPunct(int c) {
    return isGraph(c) & (isAlnum(c) ^ 1);
}

int toLower(int c) {
    return isUpper(c) != 0 ? c + ('a' - 'A') : c;
}

int toUpper(int c) {
    return isLower(c) != 0 ? c - ('a' - 'A') : c;
}

/* --- Numbers as text --------------------------------------------------------------------------- */

namespace {

constexpr int32_t mantissaBits = 52;
constexpr int32_t exponentBias = 1023;
constexpr int32_t exponentMask = 0x7ff;
constexpr uint64_t mantissaMask = (uint64_t{1} << mantissaBits) - 1;

uint64_t bitsOf(double x) {
    uint64_t bits = 0;
    __builtin_memcpy(&bits, &x, sizeof bits);
    return bits;
}

double fromBits(uint64_t bits) {
    double x = 0.0;
    __builtin_memcpy(&x, &bits, sizeof x);
    return x;
}

bool isNegative(double x) {
    constexpr int32_t signBit = 63;
    return bitsOf(x) >> signBit != 0;
}

bool isNan(double x) {
    return __builtin_isnan(x);
}

bool isInfinite(double x) {
    return __builtin_isinf(x);
}

/* All digits of a number, without any rounding: a double is a whole number times a power of two, so its decimal digits
 * come to an end. */
class Digits {
  public:
    explicit Digits(double x) {
        const uint64_t bits = bitsOf(x);
        const auto exponent = static_cast<int32_t>((bits >> mantissaBits) & exponentMask);
        const uint64_t mantissa = (bits & mantissaMask) | (exponent != 0 ? mantissaMask + 1 : 0);
        shift(mantissa, (exponent != 0 ? exponent : 1) - exponentBias - mantissaBits);
        write();
    }

    /* The place of the first digit that is not 0, as a power of ten. */
    [[nodiscard]] int32_t exponent() const { return exponent_; }

    /* The digit for 10^power. */
    [[nodiscard]] char at(int32_t power) const {
        const int32_t index = exponent_ - power;
        return index >= 0 && index < size_ ? static_cast<char>('0' + digits_[index]) : '0';
    }

    /* Leaves nothing behind 10^power, to the nearest one, and to the even one in the middle. */
    void round(int32_t power) {
        const int32_t kept = exponent_ - power + 1; /* so many digits */
        if (size_ == 0 || kept >= size_) {
            return;
        }
        if (kept < 0) {
            size_ = 0;
            exponent_ = 0;
            return;
        }
        constexpr uint8_t half = 5;
        bool isMore = digits_[kept] > half;
        if (digits_[kept] == half) {
            for (int32_t i = kept + 1; i < size_ && !isMore; i++) {
                isMore = digits_[i] != 0;
            }
            isMore = isMore || (kept > 0 && digits_[kept - 1] % 2 != 0);
        }
        size_ = kept;
        if (isMore) {
            roundUp();
        }
        if (size_ == 0) {
            exponent_ = 0;
        }
    }

    [[nodiscard]] bool isZero() const { return size_ == 0; }

    /* The power of ten of the last digit that is not 0. */
    [[nodiscard]] int32_t lastPower() const {
        int32_t last = size_ - 1;
        while (last > 0 && digits_[last] == 0) {
            last--;
        }
        return exponent_ - (last > 0 ? last : 0);
    }

  private:
    static constexpr int32_t digitsPerWord = 9;
    static constexpr uint32_t base = 1'000'000'000;
    static constexpr int32_t wholeWords = 36;     /* in front of the point: up to 10^309 */
    static constexpr int32_t fractionWords = 122; /* behind it: 1074 digits */

    void roundUp() {
        int32_t i = size_ - 1;
        while (i >= 0 && digits_[i] == digitsPerWord) {
            digits_[i--] = 0;
        }
        if (i >= 0) {
            digits_[i]++;
            return;
        }
        /* 999 became 1000, and the zeros need no place. */
        digits_[0] = 1;
        size_ = size_ > 0 ? size_ : 1;
        exponent_++;
    }

    /* words_ is one long number, with the point behind wholeWords. */
    void shift(uint64_t mantissa, int32_t exponent) {
        words_[wholeWords - 1] = static_cast<uint32_t>(mantissa % base);
        words_[wholeWords - 2] = static_cast<uint32_t>(mantissa / base);
        for (; exponent > 0; exponent -= stepOf(exponent)) {
            const int32_t bits = stepOf(exponent);
            uint64_t carry = 0;
            for (int32_t i = wholeWords - 1; i >= 0; i--) {
                const uint64_t value = (uint64_t{words_[i]} << bits) + carry;
                words_[i] = static_cast<uint32_t>(value % base);
                carry = value / base;
            }
        }
        for (; exponent < 0; exponent += stepOf(-exponent)) {
            const int32_t bits = stepOf(-exponent);
            uint64_t carry = 0;
            for (uint32_t &word : words_) {
                const uint64_t value = word + (carry * base);
                word = static_cast<uint32_t>(value >> bits);
                carry = value & ((uint64_t{1} << bits) - 1);
            }
        }
    }

    static int32_t stepOf(int32_t bits) {
        constexpr int32_t most = 24;
        return bits < most ? bits : most;
    }

    void write() {
        constexpr uint32_t ten = 10;
        bool hasBegun = false;
        for (int32_t i = 0; i < wholeWords + fractionWords; i++) {
            uint32_t word = words_[i];
            uint8_t digits[digitsPerWord];
            for (int32_t j = digitsPerWord - 1; j >= 0; j--) {
                digits[j] = static_cast<uint8_t>(word % ten);
                word /= ten;
            }
            for (int32_t j = 0; j < digitsPerWord; j++) {
                if (!hasBegun && digits[j] != 0) {
                    hasBegun = true;
                    exponent_ = ((wholeWords - i) * digitsPerWord) - j - 1;
                }
                if (hasBegun && size_ < mostDigits) {
                    digits_[size_++] = digits[j];
                }
            }
        }
    }

    /* More than any double has. */
    static constexpr int32_t mostDigits = 1100;

    uint32_t words_[wholeWords + fractionWords] = {};
    uint8_t digits_[mostDigits];
    int32_t size_ = 0;
    int32_t exponent_ = 0;
};

/* One % of a format. */
struct Conversion {
    bool isLeft = false;
    bool hasPlus = false;
    bool hasSpace = false;
    bool isAlternative = false;
    bool hasZeros = false;
    int32_t width = 0;
    int32_t precision = -1; /* -1 when there is none */
    bool isLong = false;    /* 64 bits */
    char type = '\0';
};

class Output {
  public:
    Output(char *out, size_t size) : out_(out), size_(size) {}

    void put(char character) {
        if (length_ + 1 < size_) {
            out_[length_] = character;
        }
        length_++;
    }

    void put(const char *text, size_t size) {
        for (size_t i = 0; i < size; i++) {
            put(text[i]);
        }
    }

    void fill(char character, int32_t times) {
        for (int32_t i = 0; i < times; i++) {
            put(character);
        }
    }

    [[nodiscard]] int finish() {
        if (size_ > 0) {
            out_[length_ < size_ ? length_ : size_ - 1] = '\0';
        }
        return static_cast<int>(length_);
    }

    /* Something with a sign or 0x in front of it. The zeros go between the two. */
    template <typename Write>
    void putPadded(const Conversion &conversion, const char *front, int32_t size, bool zeros, Write write) {
        const auto frontSize = static_cast<int32_t>(length(front));
        const int32_t missing = conversion.width - size - frontSize;
        if (!conversion.isLeft && !zeros) {
            fill(' ', missing);
        }
        put(front, static_cast<size_t>(frontSize));
        if (!conversion.isLeft && zeros) {
            fill('0', missing);
        }
        write();
        if (conversion.isLeft) {
            fill(' ', missing);
        }
    }

  private:
    char *out_;
    size_t size_;
    size_t length_ = 0;
};

const char *signOf(const Conversion &conversion, bool negative) {
    if (negative) {
        return "-";
    }
    return conversion.hasPlus ? "+" : (conversion.hasSpace ? " " : "");
}

void putText(Output &out, const Conversion &conversion, const char *text) {
    size_t size = 0;
    while ((conversion.precision < 0 || size < static_cast<size_t>(conversion.precision)) && text[size] != '\0') {
        size++;
    }
    out.putPadded(conversion, "", static_cast<int32_t>(size), false, [&] { out.put(text, size); });
}

void putInteger(Output &out, const Conversion &conversion, uint64_t value, const char *front, uint32_t base) {
    constexpr int32_t mostDigits = 24;
    const char *const letters = conversion.type == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
    char digits[mostDigits];
    int32_t size = 0;
    while (value != 0) {
        digits[size++] = letters[value % base];
        value /= base;
    }
    int32_t least = conversion.precision < 0 ? 1 : conversion.precision;
    if (conversion.type == 'o' && conversion.isAlternative && least <= size) {
        least = size + 1;
    }
    const int32_t zeros = size < least ? least - size : 0;
    const bool isFilled = conversion.hasZeros && conversion.precision < 0;
    out.putPadded(conversion, front, size + zeros, isFilled, [&] {
        out.fill('0', zeros);
        for (int32_t i = size - 1; i >= 0; i--) {
            out.put(digits[i]);
        }
    });
}

/* 123.45 */
void putFixed(Output &out, const Conversion &conversion, const char *sign, const Digits &digits, int32_t decimals) {
    const int32_t first = digits.isZero() || digits.exponent() < 0 ? 0 : digits.exponent();
    const bool hasPoint = decimals > 0 || conversion.isAlternative;
    const int32_t size = first + 1 + (hasPoint ? 1 : 0) + decimals;
    out.putPadded(conversion, sign, size, conversion.hasZeros, [&] {
        for (int32_t power = first; power >= 0; power--) {
            out.put(digits.at(power));
        }
        if (hasPoint) {
            out.put('.');
        }
        for (int32_t power = -1; power >= -decimals; power--) {
            out.put(digits.at(power));
        }
    });
}

/* 1.2345e+02 */
void putScientific(Output &out, const Conversion &conversion, const char *sign, const Digits &digits, int32_t decimals,
                   char letter) {
    constexpr int32_t ten = 10;
    constexpr int32_t hundred = 100;
    const int32_t exponent = digits.isZero() ? 0 : digits.exponent();
    const int32_t shown = exponent < 0 ? -exponent : exponent;
    const bool hasPoint = decimals > 0 || conversion.isAlternative;
    const int32_t size = 1 + (hasPoint ? 1 : 0) + decimals + 2 + (shown >= hundred ? 3 : 2);
    out.putPadded(conversion, sign, size, conversion.hasZeros, [&] {
        out.put(digits.at(exponent));
        if (hasPoint) {
            out.put('.');
        }
        for (int32_t i = 1; i <= decimals; i++) {
            out.put(digits.at(exponent - i));
        }
        out.put(letter);
        out.put(exponent < 0 ? '-' : '+');
        if (shown >= hundred) {
            out.put(static_cast<char>('0' + (shown / hundred)));
        }
        out.put(static_cast<char>('0' + (shown / ten % ten)));
        out.put(static_cast<char>('0' + (shown % ten)));
    });
}

void putDouble(Output &out, const Conversion &conversion, double value) {
    constexpr int32_t usual = 6;
    const bool isUpperCase = isUpper(conversion.type) != 0;
    const char *const sign = signOf(conversion, isNegative(value));
    if (isNan(value) || isInfinite(value)) {
        const char *const name = isNan(value) ? (isUpperCase ? "NAN" : "nan") : (isUpperCase ? "INF" : "inf");
        out.putPadded(conversion, sign, 3, false, [&] { out.put(name, 3); });
        return;
    }
    Digits digits(value);
    int32_t precision = conversion.precision < 0 ? usual : conversion.precision;
    const char type = static_cast<char>(toLower(conversion.type));
    const char letter = isUpperCase ? 'E' : 'e';
    if (type == 'f') {
        digits.round(-precision);
        putFixed(out, conversion, sign, digits, precision);
        return;
    }
    if (type == 'e') {
        digits.round(digits.exponent() - precision);
        putScientific(out, conversion, sign, digits, precision, letter);
        return;
    }
    /* The shorter one of both, without zeros at the end. */
    constexpr int32_t smallest = -4;
    precision = precision == 0 ? 1 : precision;
    digits.round(digits.exponent() - precision + 1);
    const int32_t exponent = digits.isZero() ? 0 : digits.exponent();
    const bool isScientific = exponent < smallest || exponent >= precision;
    const int32_t last = digits.isZero() ? 0 : digits.lastPower();
    if (isScientific) {
        const int32_t decimals = conversion.isAlternative ? precision - 1 : exponent - last;
        putScientific(out, conversion, sign, digits, decimals, letter);
    } else {
        const int32_t needed = last < 0 ? -last : 0;
        putFixed(out, conversion, sign, digits, conversion.isAlternative ? precision - 1 - exponent : needed);
    }
}

/* What follows after a %. Returns the place after it. */
const char *readConversion(const char *at, Conversion &conversion, va_list &arguments) {
    constexpr int32_t ten = 10;
    for (;; at++) {
        if (*at == '-') {
            conversion.isLeft = true;
        } else if (*at == '+') {
            conversion.hasPlus = true;
        } else if (*at == ' ') {
            conversion.hasSpace = true;
        } else if (*at == '#') {
            conversion.isAlternative = true;
        } else if (*at == '0') {
            conversion.hasZeros = true;
        } else {
            break;
        }
    }
    const auto readNumber = [&at, &arguments] {
        int32_t number = 0;
        if (*at == '*') {
            at++;
            return static_cast<int32_t>(va_arg(arguments, int));
        }
        while (isDigit(*at) != 0) {
            number = (number * ten) + (*at++ - '0');
        }
        return number;
    };
    conversion.width = readNumber();
    if (conversion.width < 0) {
        conversion.isLeft = true;
        conversion.width = -conversion.width;
    }
    if (*at == '.') {
        at++;
        conversion.precision = readNumber();
    }
    while (*at == 'l' || *at == 'z' || *at == 'h' || *at == 'j' || *at == 't' || *at == 'q') {
        conversion.isLong = conversion.isLong || *at != 'h';
        at++;
    }
    conversion.type = *at;
    return *at != '\0' ? at + 1 : at;
}

} // namespace

int formatList(char *out, size_t size, const char *format, va_list list) {
    constexpr uint32_t octal = 8;
    constexpr uint32_t decimal = 10;
    constexpr uint32_t hexadecimal = 16;
    Output output(out, size);
    va_list arguments;
    va_copy(arguments, list);
    while (*format != '\0') {
        if (*format != '%') {
            output.put(*format++);
            continue;
        }
        Conversion conversion;
        format = readConversion(format + 1, conversion, arguments);
        switch (conversion.type) {
        case 'd':
        case 'i': {
            const int64_t value = conversion.isLong ? va_arg(arguments, long long) : va_arg(arguments, int);
            const uint64_t size64 = value < 0 ? 0 - static_cast<uint64_t>(value) : static_cast<uint64_t>(value);
            putInteger(output, conversion, size64, signOf(conversion, value < 0), decimal);
            break;
        }
        case 'u':
        case 'o':
        case 'x':
        case 'X': {
            const uint64_t value =
                conversion.isLong ? va_arg(arguments, unsigned long long) : va_arg(arguments, unsigned int);
            const bool isHex = conversion.type == 'x' || conversion.type == 'X';
            const bool hasFront = isHex && conversion.isAlternative && value != 0;
            putInteger(output, conversion, value, hasFront ? (conversion.type == 'x' ? "0x" : "0X") : "",
                       isHex ? hexadecimal : (conversion.type == 'o' ? octal : decimal));
            break;
        }
        case 'p': {
            conversion.type = 'x';
            conversion.precision = -1;
            putInteger(output, conversion, reinterpret_cast<uintptr_t>(va_arg(arguments, void *)), "0x", hexadecimal);
            break;
        }
        case 'c': {
            const auto character = static_cast<char>(va_arg(arguments, int));
            output.putPadded(conversion, "", 1, false, [&] { output.put(character); });
            break;
        }
        case 's':
            putText(output, conversion, va_arg(arguments, const char *));
            break;
        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G':
            putDouble(output, conversion, va_arg(arguments, double));
            break;
        case '%':
            output.put('%');
            break;
        default: /* nothing that Lua lets through */
            break;
        }
    }
    va_end(arguments);
    return output.finish();
}

int format(char *out, size_t size, const char *text, ...) {
    va_list arguments;
    va_start(arguments, text);
    const int length = formatList(out, size, text, arguments);
    va_end(arguments);
    return length;
}

/* --- Text as numbers --------------------------------------------------------------------------- */

namespace {

/* value * 10^exponent, with 64 bits for the digits. */
long double scaleByTen(long double value, int32_t exponent) {
    constexpr int32_t largest = 5000; /* far out of the range of a double */
    constexpr int32_t exact = 27;     /* 10^27 is the largest power that has no rounding */
    static constexpr long double powers[] = {
        1e0L,  1e1L,  1e2L,  1e3L,  1e4L,  1e5L,  1e6L,  1e7L,  1e8L,  1e9L,  1e10L, 1e11L, 1e12L, 1e13L,
        1e14L, 1e15L, 1e16L, 1e17L, 1e18L, 1e19L, 1e20L, 1e21L, 1e22L, 1e23L, 1e24L, 1e25L, 1e26L, 1e27L,
    };
    const bool isDivided = exponent < 0;
    int32_t left = isDivided ? -exponent : exponent;
    left = left < largest ? left : largest;
    /* Large ones by squaring, which is the most precise way without a table. */
    long double factor = powers[left % (exact + 1)];
    long double step = powers[exact] * powers[1]; /* 10^28 */
    for (int32_t times = left / (exact + 1); times != 0; times /= 2) {
        if (times % 2 != 0) {
            factor *= step;
        }
        step *= step;
    }
    return isDivided ? value / factor : value * factor;
}

} // namespace

double toDouble(const char *text, char **end) {
    constexpr uint64_t mostMantissa = 1'000'000'000'000'000'000; /* one more digit still fits */
    constexpr int32_t ten = 10;
    constexpr int32_t mostExponent = 100'000;
    const char *at = text;
    while (isSpace(*at) != 0) {
        at++;
    }
    const bool negative = *at == '-';
    if (*at == '-' || *at == '+') {
        at++;
    }
    uint64_t mantissa = 0;
    int32_t exponent = 0;
    bool hasDigits = false;
    bool isBehindPoint = false;
    for (;; at++) {
        if (*at == '.' && !isBehindPoint) {
            isBehindPoint = true;
        } else if (isDigit(*at) != 0) {
            hasDigits = true;
            if (mantissa < mostMantissa) {
                mantissa = (mantissa * ten) + static_cast<uint64_t>(*at - '0');
                exponent -= isBehindPoint ? 1 : 0;
            } else {
                exponent += isBehindPoint ? 0 : 1;
            }
        } else {
            break;
        }
    }
    if (!hasDigits) {
        *end = const_cast<char *>(text); // NOLINT(cppcoreguidelines-pro-type-const-cast): as strtod does
        return 0.0;
    }
    if (*at == 'e' || *at == 'E') {
        const char *power = at + 1;
        const bool isSmall = *power == '-';
        if (*power == '-' || *power == '+') {
            power++;
        }
        if (isDigit(*power) != 0) {
            int32_t number = 0;
            for (; isDigit(*power) != 0; power++) {
                number = number < mostExponent ? (number * ten) + (*power - '0') : number;
            }
            exponent += isSmall ? -number : number;
            at = power;
        }
    }
    *end = const_cast<char *>(at); // NOLINT(cppcoreguidelines-pro-type-const-cast): as strtod does
    const auto exact = static_cast<long double>(mantissa);
    const auto value = static_cast<double>(scaleByTen(exact, mantissa != 0 ? exponent : 0));
    return negative ? -value : value;
}

/* --- Mathematics -------------------------------------------------------------------------------- */

/* The processor has most of it, with more digits than a double. */

namespace {

constexpr double infinity = __builtin_huge_val();
constexpr double notANumber = __builtin_nan("");
constexpr double wholeFrom = 4503599627370496.0; /* 2^52: from there on every double is whole */

/* y * log2(x) */
long double timesLog2(long double x, long double y) {
    long double result = 0.0L;
    __asm__("fyl2x" : "=t"(result) : "0"(x), "u"(y) : "st(1)");
    return result;
}

/* 2^x */
long double twoTo(long double x) {
    long double whole = 0.0L;
    long double rest = 0.0L;
    long double result = 0.0L;
    __asm__("frndint" : "=t"(whole) : "0"(x));
    rest = x - whole;
    __asm__("f2xm1" : "=t"(result) : "0"(rest));
    result += 1.0L;
    __asm__("fscale" : "=t"(result) : "0"(result), "u"(whole));
    return result;
}

/* What the processor takes for an angle. */
bool isAngle(double x) {
    constexpr double most = 9.2e18; /* 2^63 */
    return x > -most && x < most;
}

bool isWhole(double x) {
    return floor(x) == x;
}

bool isOdd(double x) {
    constexpr double mostExact = wholeFrom * 2.0;
    return isWhole(x) && x > -mostExact && x < mostExact && (static_cast<int64_t>(x) & 1) != 0;
}

} // namespace

uint16_t setNumberMode(uint16_t mode) {
    uint16_t before = 0;
    __asm__ volatile("fnstcw %0; fldcw %1" : "=m"(before) : "m"(mode));
    return before;
}

double floor(double x) {
    if (!(x > -wholeFrom && x < wholeFrom)) {
        return x;
    }
    const auto whole = static_cast<double>(static_cast<int64_t>(x));
    if (whole == x) {
        return x; /* also keeps the sign of -0 */
    }
    return whole > x ? whole - 1.0 : whole;
}

double ceil(double x) {
    return -floor(-x);
}

double remainder(double x, double y) {
    if (isNan(x) || isNan(y) || isInfinite(x) || y == 0.0) {
        return notANumber;
    }
    if (isInfinite(y)) {
        return x;
    }
    constexpr uint16_t isPartly = 0x400;
    long double result = x;
    uint16_t status = 0;
    do {
        __asm__("fprem; fnstsw %1" : "=t"(result), "=a"(status) : "0"(result), "u"(static_cast<long double>(y)));
    } while ((status & isPartly) != 0);
    return static_cast<double>(result);
}

double sin(double x) {
    long double result = x;
    __asm__("fsin" : "=t"(result) : "0"(result));
    return isAngle(x) ? static_cast<double>(result) : notANumber;
}

double cos(double x) {
    long double result = x;
    __asm__("fcos" : "=t"(result) : "0"(result));
    return isAngle(x) ? static_cast<double>(result) : notANumber;
}

double tan(double x) {
    long double sine = x;
    long double cosine = x;
    __asm__("fsin" : "=t"(sine) : "0"(sine));
    __asm__("fcos" : "=t"(cosine) : "0"(cosine));
    return isAngle(x) ? static_cast<double>(sine / cosine) : notANumber;
}

double atan2(double y, double x) {
    long double result = 0.0L;
    __asm__("fpatan" : "=t"(result) : "0"(static_cast<long double>(x)), "u"(static_cast<long double>(y)) : "st(1)");
    return static_cast<double>(result);
}

namespace {

/* The other side of a triangle whose longest side is 1. */
double otherSide(double x) {
    const long double wide = x;
    long double result = (1.0L - wide) * (1.0L + wide);
    __asm__("fsqrt" : "=t"(result) : "0"(result));
    return static_cast<double>(result);
}

} // namespace

double asin(double x) {
    return x >= -1.0 && x <= 1.0 ? atan2(x, otherSide(x)) : notANumber;
}

double acos(double x) {
    return x >= -1.0 && x <= 1.0 ? atan2(otherSide(x), x) : notANumber;
}

double exp(double x) {
    constexpr long double log2OfE = 1.4426950408889634073599246810018921L;
    constexpr double most = 1100.0; /* beyond that it is infinite or 0 */
    if (isNan(x)) {
        return x;
    }
    if (x > most || x < -most) {
        return x > 0.0 ? infinity : 0.0;
    }
    return static_cast<double>(twoTo(static_cast<long double>(x) * log2OfE));
}

namespace {

/* log2(x) * factor */
double logarithm(double x, long double factor) {
    if (isNan(x) || x < 0.0) {
        return notANumber;
    }
    if (x == 0.0) {
        return -infinity;
    }
    return isInfinite(x) ? infinity : static_cast<double>(timesLog2(x, factor));
}

} // namespace

double log(double x) {
    constexpr long double logOf2 = 0.6931471805599453094172321214581766L;
    return logarithm(x, logOf2);
}

double log2(double x) {
    return logarithm(x, 1.0L);
}

double log10(double x) {
    constexpr long double log10Of2 = 0.3010299956639811952137388947244930L;
    return logarithm(x, log10Of2);
}

double power(double x, double y) {
    if (y == 0.0 || x == 1.0) {
        return 1.0;
    }
    if (isNan(x) || isNan(y)) {
        return notANumber;
    }
    const double size = isNegative(x) ? -x : x;
    if (isInfinite(y)) {
        if (size == 1.0) {
            return 1.0;
        }
        return (size > 1.0) == (y > 0.0) ? infinity : 0.0;
    }
    const bool negative = isNegative(x) && isOdd(y);
    if (size == 0.0 || isInfinite(size)) {
        const double result = (size == 0.0) == (y > 0.0) ? 0.0 : infinity;
        return negative ? -result : result;
    }
    if (isNegative(x) && !isWhole(y)) {
        return notANumber;
    }
    constexpr int32_t mostSteps = 64;
    long double result = 1.0L;
    const double steps = y < 0.0 ? -y : y;
    if (isWhole(y) && steps <= mostSteps) {
        /* Exact as long as the numbers are small, as in 3^4. */
        long double square = size;
        for (auto left = static_cast<int32_t>(steps); left != 0; left /= 2) {
            result *= left % 2 != 0 ? square : 1.0L;
            square *= square;
        }
        result = y < 0.0 ? 1.0L / result : result;
    } else {
        constexpr long double most = 16000.0L; /* what a long double can hold */
        const long double exponent = timesLog2(size, y);
        result = exponent > most ? static_cast<long double>(infinity) : (exponent < -most ? 0.0L : twoTo(exponent));
    }
    const auto rounded = static_cast<double>(result);
    return negative ? -rounded : rounded;
}

double scale(double x, int exponent) {
    constexpr int most = 5000;
    exponent = exponent > most ? most : (exponent < -most ? -most : exponent);
    long double result = x;
    __asm__("fscale" : "=t"(result) : "0"(result), "u"(static_cast<long double>(exponent)));
    return static_cast<double>(result);
}

double splitExponent(double x, int *exponent) {
    constexpr double toNormal = 18014398509481984.0; /* 2^54 */
    constexpr int normalShift = 54;
    *exponent = 0;
    if (x == 0.0 || isNan(x) || isInfinite(x)) {
        return x;
    }
    int shift = 0;
    if (((bitsOf(x) >> mantissaBits) & exponentMask) == 0) {
        x *= toNormal;
        shift = normalShift;
    }
    const uint64_t bits = bitsOf(x);
    *exponent = static_cast<int>((bits >> mantissaBits) & exponentMask) - (exponentBias - 1) - shift;
    constexpr uint64_t half = uint64_t{exponentBias - 1} << mantissaBits;
    return fromBits((bits & ~(uint64_t{exponentMask} << mantissaBits)) | half);
}

/* --- Jumps --------------------------------------------------------------------------------------- */

__asm__(R"(
    .text
    .globl olSaveJump
    .hidden olSaveJump
    .type olSaveJump, @function
olSaveJump:
    movq %rbx, 0(%rdi)
    movq %rbp, 8(%rdi)
    movq %r12, 16(%rdi)
    movq %r13, 24(%rdi)
    movq %r14, 32(%rdi)
    movq %r15, 40(%rdi)
    leaq 8(%rsp), %rdx
    movq %rdx, 48(%rdi)
    movq (%rsp), %rdx
    movq %rdx, 56(%rdi)
    fnstcw 64(%rdi)
    xorl %eax, %eax
    ret

    .globl olJump
    .hidden olJump
    .type olJump, @function
olJump:
    movl %esi, %eax
    fldcw 64(%rdi)
    movq 0(%rdi), %rbx
    movq 8(%rdi), %rbp
    movq 16(%rdi), %r12
    movq 24(%rdi), %r13
    movq 32(%rdi), %r14
    movq 40(%rdi), %r15
    movq 48(%rdi), %rsp
    jmpq *56(%rdi)

    .globl olRunOnStack
    .hidden olRunOnStack
    .type olRunOnStack, @function
olRunOnStack:
    pushq %rbp
    movq %rsp, %rbp
    movq %rdx, %rsp
    andq $-16, %rsp
    movq %rdi, %rax
    movq %rsi, %rdi
    movq %rbp, %rsi
    callq *%rax
    movq %rbp, %rsp
    popq %rbp
    ret
)");

} // namespace ol::libc
