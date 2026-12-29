#include "core/lua_libc.hpp"
#include "core/lua_steps.hpp"

/* Lua itself, as one unit. See base/third_party/lua/README.md. */

#include <float.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wimplicit-fallthrough"
#pragma clang diagnostic ignored "-Wdeprecated"

/* --- The C library for it ------------------------------------------------------------------------ */

#define memcpy __builtin_memcpy
#define memcmp ol::libc::compareBytes
#define strlen ol::libc::length
#define strcpy ol::libc::copy
#define strcmp ol::libc::compare
#define strcoll ol::libc::compare
#define strncmp ol::libc::compareStart
#define strchr ol::libc::findChar
#define strpbrk ol::libc::findAny
#define strstr ol::libc::findText
#define strspn ol::libc::lengthOf
#define memchr ol::libc::findByte

#define iscntrl ol::libc::isControl
#define isdigit ol::libc::isDigit
#define isxdigit ol::libc::isHexDigit
#define islower ol::libc::isLower
#define isupper ol::libc::isUpper
#define isalpha ol::libc::isLetter
#define isalnum ol::libc::isAlnum
#define isspace ol::libc::isSpace
#define ispunct ol::libc::isPunct
#define isgraph ol::libc::isGraph
#define tolower ol::libc::toLower
#define toupper ol::libc::toUpper

#define snprintf ol::libc::format
#define strtod ol::libc::toDouble

#define floor ol::libc::floor
#define ceil ol::libc::ceil
#define fmod ol::libc::remainder
#define fabs __builtin_fabs
#define sqrt __builtin_sqrt
#define sin ol::libc::sin
#define cos ol::libc::cos
#define tan ol::libc::tan
#define asin ol::libc::asin
#define acos ol::libc::acos
#define atan2 ol::libc::atan2
#define exp ol::libc::exp
#define log ol::libc::log
#define log2 ol::libc::log2
#define log10 ol::libc::log10
#define pow ol::libc::power
#define ldexp ol::libc::scale
#define frexp ol::libc::splitExponent

#undef HUGE_VAL
#define HUGE_VAL __builtin_huge_val()
#define abort __builtin_trap
#define abs __builtin_abs
#define time(place) ol::luaSeed()

/* --- How it is set up ------------------------------------------------------------------------------ */

#define lua_getlocaledecpoint() '.'
#define l_signalT int
#define l_randomizePivot() static_cast<unsigned int>(ol::luaSeed())
#define luai_makeseed(L) static_cast<unsigned int>(ol::luaSeed())
#define luai_countstep(L) ol::countLuaSteps(L, 1)
#define luai_countsteps(L, steps) ol::countLuaSteps(L, steps)

/* Levels of calls between C and Lua, for the size of LuaStack. */
#define LUAI_MAXCCALLS 160

/* Errors jump back to where the script was started, as there are no exceptions. */
#if __has_feature(address_sanitizer)
extern "C" void __asan_handle_no_return();
#define LUAI_THROW(L, c) (__asan_handle_no_return(), ol::libc::olJump(&(c)->b, 1))
#define LUAI_ASSERT
#define LUA_USE_APICHECK
#define assert(condition) ((condition) ? (void)0 : __builtin_trap())
#else
#define LUAI_THROW(L, c) ol::libc::olJump(&(c)->b, 1)
#endif
#define LUAI_TRY(L, c, a)                                                                                              \
    if (ol::libc::olSaveJump(&(c)->b) == 0) {                                                                          \
        a                                                                                                              \
    }
#define luai_jmpbuf ol::libc::JumpPlace

/* Lua's texts are longer than the array at the end of their struct says. */
#if __has_feature(undefined_behavior_sanitizer)
#pragma clang attribute push(__attribute__((no_sanitize("bounds"))), apply_to = function)
#endif

/* All in one unit, so only what a program uses is seen from outside. */
#define LUA_CORE
#define LUA_LIB
#include "../../third_party/lua/lprefix.h"

#include "../../third_party/lua/lua.h"

#undef LUAI_FUNC
#undef LUAI_DDEC
#undef LUAI_DDEF
#define LUAI_FUNC static
#define LUAI_DDEC(def)
#define LUAI_DDEF static

#include "../../third_party/lua/lzio.c"

#include "../../third_party/lua/lctype.c"
#include "../../third_party/lua/lmem.c"
#include "../../third_party/lua/lopcodes.c"

#include "../../third_party/lua/ldump.c"
#include "../../third_party/lua/lgc.c"
#include "../../third_party/lua/llex.c"
#include "../../third_party/lua/lstate.c"
#include "../../third_party/lua/lundump.c"

#include "../../third_party/lua/lcode.c"
#include "../../third_party/lua/ldebug.c"
#include "../../third_party/lua/lfunc.c"
#include "../../third_party/lua/lobject.c"
#include "../../third_party/lua/lparser.c"
#include "../../third_party/lua/ltm.c"

#include "../../third_party/lua/lstring.c"
#include "../../third_party/lua/ltable.c"

#include "../../third_party/lua/ldo.c"

#include "../../third_party/lua/lvm.c"

#include "../../third_party/lua/lapi.c"

#include "../../third_party/lua/lauxlib.c"

#include "../../third_party/lua/lbaselib.c"
#include "../../third_party/lua/lcorolib.c"
#include "../../third_party/lua/lmathlib.c"
#include "../../third_party/lua/lstrlib.c"
#include "../../third_party/lua/ltablib.c"
#include "../../third_party/lua/lutf8lib.c"

#if __has_feature(undefined_behavior_sanitizer)
#pragma clang attribute pop
#endif
