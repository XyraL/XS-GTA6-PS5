#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/* The few functions of the C library that Lua uses. There is no C library in the game. They have names of their own, as
 * the tests run where there is one. Letters are ASCII, and there is no locale. */

namespace ol::libc {

/* --- Memory and text --------------------------------------------------------------------------- */

int compareBytes(const void *a, const void *b, size_t size);
const void *findByte(const void *bytes, int byte, size_t size);
size_t length(const char *text);
char *copy(char *out, const char *text);
int compare(const char *a, const char *b);
int compareStart(const char *a, const char *b, size_t size);
const char *findChar(const char *text, int character);
const char *findAny(const char *text, const char *characters);
const char *findText(const char *text, const char *part);
size_t lengthOf(const char *text, const char *characters); /* of the start that has nothing else */

/* --- Letters ----------------------------------------------------------------------------------- */

int isControl(int c);
int isDigit(int c);
int isHexDigit(int c);
int isLower(int c);
int isUpper(int c);
int isLetter(int c);
int isAlnum(int c);
int isSpace(int c);
int isPunct(int c);
int isGraph(int c);
int toLower(int c);
int toUpper(int c);

/* --- Numbers as text --------------------------------------------------------------------------- */

/* Like snprintf, with all of its flags. It has no %a and no %n. */
int format(char *out, size_t size, const char *format, ...);
int formatList(char *out, size_t size, const char *format, va_list arguments);

/* Like strtod, for decimal numbers. */
double toDouble(const char *text, char **end);

/* --- Mathematics -------------------------------------------------------------------------------- */

/* The processor can round its long numbers (long double) to fewer digits, which it does in some programs. The functions
 * here, and those that read numbers, need all of them. This returns the mode that was on before, to go back to it. */
inline constexpr uint16_t wideNumbers = 0x37f;
uint16_t setNumberMode(uint16_t mode);

double floor(double x);
double ceil(double x);
double remainder(double x, double y); /* like fmod */
double sin(double x);
double cos(double x);
double tan(double x);
double asin(double x);
double acos(double x);
double atan2(double y, double x);
double exp(double x);
double log(double x);
double log2(double x);
double log10(double x);
double power(double x, double y);
double scale(double x, int exponent);          /* like ldexp */
double splitExponent(double x, int *exponent); /* like frexp */

/* --- Jumps --------------------------------------------------------------------------------------- */

/* The registers that a function has to keep, the stack, the place to go on and the mode for numbers. */
struct JumpPlace {
    uint64_t registers[9];
};

/* Like setjmp and longjmp. */
extern "C" int olSaveJump(JumpPlace *place) __attribute__((returns_twice));
extern "C" [[noreturn]] void olJump(JumpPlace *place, int value);

/* Runs a function on another stack, whose end is given. It gets the place on this stack below which nothing is in use.
 */
extern "C" void olRunOnStack(void (*work)(void *data, void *before), void *data, void *end);

} // namespace ol::libc
