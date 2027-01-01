#include "check.hpp"
#include "game.hpp"

#include "core/lua_heap.hpp"
#include "core/lua_libc.hpp"
#include "ol/lua.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace ol;

namespace {

template <typename... Values> std::string mine(const char *format, Values... values) {
    char text[512];
    libc::format(text, sizeof text, format, values...);
    return text;
}

template <typename... Values> std::string theirs(const char *format, Values... values) {
    char text[512];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-security"
#pragma clang diagnostic ignored "-Wformat-nonliteral"
    std::snprintf(text, sizeof text, format, values...);
#pragma clang diagnostic pop
    return text;
}

double anyDouble(std::mt19937_64 &random) {
    const uint64_t bits = random();
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

/* How many doubles there are between two of them. */
int64_t stepsBetween(double a, double b) {
    if (a == b || (std::isnan(a) && std::isnan(b))) {
        return 0;
    }
    if (std::isnan(a) || std::isnan(b) || std::isinf(a) || std::isinf(b) || std::signbit(a) != std::signbit(b)) {
        return INT64_MAX;
    }
    int64_t x = 0;
    int64_t y = 0;
    std::memcpy(&x, &a, sizeof x);
    std::memcpy(&y, &b, sizeof y);
    return std::llabs(x - y);
}

/* As the functions need it, and as it is while a script runs. */
class WideNumbers {
  public:
    WideNumbers() : before_(libc::setNumberMode(libc::wideNumbers)) {}
    ~WideNumbers() { libc::setNumberMode(before_); }
    WideNumbers(const WideNumbers &) = delete;
    WideNumbers &operator=(const WideNumbers &) = delete;

  private:
    uint16_t before_;
};

/* Runs a text and gives what it returns, or the error. */
class Script {
  public:
    explicit Script(size_t memory = 0x40000) : state_(openLua(memory)) {}
    ~Script() { closeLua(state_); }
    Script(const Script &) = delete;
    Script &operator=(const Script &) = delete;

    std::string run(const std::string &text, int64_t steps = luaSteps) {
        text_ = text;
        result_.clear();
        char error[160] = "";
        const bool isDone = runLua(
            state_,
            [](lua_State *state) {
                auto &script = *static_cast<Script *>(lua_touserdata(state, 1));
                if (luaL_loadbufferx(state, script.text_.data(), script.text_.size(), "=script", "t") != LUA_OK) {
                    return lua_error(state);
                }
                lua_call(state, 0, 1);
                size_t length = 0;
                const char *const result = luaL_tolstring(state, -1, &length);
                script.result_.assign(result, length);
                return 0;
            },
            this, error, steps);
        return isDone ? result_ : "error: " + std::string(error);
    }

    [[nodiscard]] lua_State *state() const { return state_; }

  private:
    lua_State *state_;
    std::string text_;
    std::string result_;
};

std::string runOnce(const std::string &text) {
    return Script().run(text);
}

} // namespace

/* --- The library ------------------------------------------------------------------------------- */

TEST(formatsNumbersLikeTheUsualLibrary) {
    std::mt19937_64 random(1);
    const char *const formats[] = {"%.14g", "%.17g", "%g",     "%.3f",  "%f",   "%10.2f", "%-12.3e|", "%+.0f",
                                   "% g",   "%#g",   "%08.2f", "%.0e",  "%E",   "%G",     "%#.0f",    "%.30g",
                                   "%.20f", "%5g",   "%-9g|",  "%+08g", "%.1f", "%.2f",   "%.40e",    "%015.4g"};
    const double special[] = {
        0.0,     -0.0, 1.0,  0.1,   0.5,      1.5,       2.5,    0.125, 9.995, 99.5,
        999.5,   1e15, 1e16, 1e17,  123456.0, 1234567.0, 0.0001, 1e-5,  1e300, 5e-324,
        1.7e308, 1e22, 1e23, -1.25, INFINITY, -INFINITY, 4.35,   0.3,   1e100, 2.2250738585072014e-308};
    for (const char *const format : formats) {
        for (const double value : special) {
            CHECK_EQUAL(mine(format, value), theirs(format, value));
        }
        for (int i = 0; i < 300; i++) {
            const double any = anyDouble(random);
            if (!std::isnan(any)) {
                CHECK_EQUAL(mine(format, any), theirs(format, any));
            }
            const double usual = (static_cast<double>(random() % 2'000'000) - 1'000'000.0) / 1000.0;
            CHECK_EQUAL(mine(format, usual), theirs(format, usual));
        }
    }
}

TEST(formatsWholeNumbersAndTextLikeTheUsualLibrary) {
    const char *const formats[] = {"%d",    "%5d", "%-5d|", "%05d", "%+d", "% d", "%.3d",
                                   "%8.3d", "%x",  "%X",    "%#x",  "%o",  "%#o", "%u"};
    for (const char *const format : formats) {
        for (const int value : {0, 1, -1, 42, -42, 1000, INT32_MAX, INT32_MIN}) {
            CHECK_EQUAL(mine(format, value), theirs(format, value));
        }
    }
    for (const long long value : {0LL, -1LL, INT64_MAX + 0LL, INT64_MIN + 0LL}) {
        CHECK_EQUAL(mine("%lld|%20lld|%llx", value, value, value), theirs("%lld|%20lld|%llx", value, value, value));
    }
    CHECK_EQUAL(mine("%s|%5s|%-5s|%.2s|%c|%%", "abc", "ab", "ab", "abc", 'x'), "abc|   ab|ab   |ab|x|%");
    CHECK_EQUAL(mine("%*d|%.*f", 5, 42, 2, 1.005), theirs("%*d|%.*f", 5, 42, 2, 1.005));
    char small[4];
    CHECK_EQUAL(libc::format(small, sizeof small, "%s", "abcdef"), 6);
    CHECK_EQUAL(small, "abc");
}

TEST(readsNumbersLikeTheUsualLibrary) {
    const WideNumbers wide;
    std::mt19937_64 random(2);
    const auto check = [](const std::string &text) {
        char *mineEnd = nullptr;
        char *theirEnd = nullptr;
        const double my = libc::toDouble(text.c_str(), &mineEnd);
        const double their = std::strtod(text.c_str(), &theirEnd);
        CHECK_EQUAL(mineEnd - text.c_str(), theirEnd - text.c_str());
        CHECK(stepsBetween(my, their) <= 1);
    };
    for (const char *const text : {"0",
                                   "1",
                                   "-1.5",
                                   ".5",
                                   "5.",
                                   "1e3",
                                   "1e+3x",
                                   "1e",
                                   "1e-",
                                   "  12 ",
                                   "",
                                   ".",
                                   "-",
                                   "1.7976931348623157e308",
                                   "1e400",
                                   "1e-400",
                                   "4.9e-324",
                                   "0.1",
                                   "0.30000000000000004",
                                   "123456789012345678901234567890",
                                   "0e99999999999"}) {
        check(text);
    }
    int32_t different = 0;
    for (int i = 0; i < 5000; i++) {
        const double any = anyDouble(random);
        if (std::isfinite(any)) {
            check(theirs("%.17g", any));
            const double usual = (static_cast<double>(random() % 2'000'000'000) - 1e9) / 1e5;
            const std::string text = theirs("%.14g", usual);
            char *end = nullptr;
            different += libc::toDouble(text.c_str(), &end) == std::strtod(text.c_str(), nullptr) ? 0 : 1;
        }
    }
    CHECK_EQUAL(different, 0); /* numbers as people write them are exact */
}

TEST(calculatesLikeTheUsualLibrary) {
    const WideNumbers wide;
    std::mt19937_64 random(3);
    const auto isClose = [](double a, double b) { return stepsBetween(a, b) <= 1; };
    const double special[] = {0.0,  -0.0,   1.0,   -1.0, 0.5,   2.0,      -2.0,      3.0,
                              10.0, 1e-300, 1e300, 0.1,  100.0, INFINITY, -INFINITY, NAN};
    const auto checkOne = [&](double x) {
        CHECK(isClose(libc::floor(x), std::floor(x)));
        CHECK(isClose(libc::ceil(x), std::ceil(x)));
        CHECK(isClose(libc::exp(x), std::exp(x)));
        CHECK(isClose(libc::log(x), std::log(x)));
        CHECK(isClose(libc::log2(x), std::log2(x)));
        CHECK(stepsBetween(libc::log10(x), std::log10(x)) <= 2);
        CHECK(isClose(libc::asin(x), std::asin(x)));
        CHECK(isClose(libc::acos(x), std::acos(x)));
        int mineExponent = 0;
        int theirExponent = 0;
        const double part = libc::splitExponent(x, &mineExponent);
        CHECK(isClose(part, std::frexp(x, &theirExponent)));
        CHECK(!std::isfinite(x) || mineExponent == theirExponent);
        CHECK(isClose(libc::scale(x, 3), std::ldexp(x, 3)));
        CHECK(isClose(libc::scale(x, -40), std::ldexp(x, -40)));
        if (std::abs(x) < 1000.0) {
            CHECK(std::abs(libc::sin(x) - std::sin(x)) < 1e-15);
            CHECK(std::abs(libc::cos(x) - std::cos(x)) < 1e-15);
        }
    };
    const auto checkTwo = [&](double x, double y) {
        CHECK(isClose(libc::power(x, y), std::pow(x, y)));
        CHECK(isClose(libc::atan2(x, y), std::atan2(x, y)));
        CHECK(isClose(libc::remainder(x, y), std::fmod(x, y)));
    };
    for (const double x : special) {
        checkOne(x);
        for (const double y : special) {
            checkTwo(x, y);
        }
    }
    for (int i = 0; i < 3000; i++) {
        const double x = (static_cast<double>(random() % 2'000'000) - 1e6) / 7e3;
        const double y = (static_cast<double>(random() % 2'000'000) - 1e6) / 9e4;
        checkOne(x);
        checkOne(x / 143.0);
        checkOne(anyDouble(random));
        checkTwo(x, y);
        checkTwo(x, std::floor(y));
    }
    CHECK_EQUAL(libc::power(3.0, 4.0), 81.0);
    CHECK_EQUAL(libc::power(10.0, 3.0), 1000.0);
    CHECK_EQUAL(libc::power(2.0, 0.5), std::sqrt(2.0));
}

TEST(givesOutMemory) {
    constexpr size_t size = 0x20000;
    alignas(16) static uint8_t block[size];
    LuaHeap heap;
    heap.reset(block, size);
    struct Part {
        uint8_t *place;
        size_t size;
        uint8_t mark;
    };
    std::vector<Part> parts;
    std::mt19937 random(4);
    const auto isWhole = [](const Part &part, size_t length) {
        return std::all_of(part.place, part.place + length, [&](uint8_t byte) { return byte == part.mark; });
    };
    for (int i = 0; i < 60'000; i++) {
        const size_t wanted = random() % (random() % 8 == 0 ? 6000 : 200) + 1;
        if (parts.empty() || random() % 3 == 0) {
            auto *const place = static_cast<uint8_t *>(heap.allocate(wanted));
            if (place) {
                CHECK(place >= block && place + wanted <= block + size);
                CHECK_EQUAL(reinterpret_cast<uintptr_t>(place) % 16, 0U);
                parts.push_back({place, wanted, static_cast<uint8_t>(random())});
                std::memset(place, parts.back().mark, wanted);
            }
            continue;
        }
        const size_t index = random() % parts.size();
        Part &part = parts[index];
        CHECK(isWhole(part, part.size));
        if (random() % 2 == 0) {
            auto *const place = static_cast<uint8_t *>(heap.resize(part.place, wanted));
            CHECK(place != nullptr || wanted > part.size);
            if (place) {
                part.place = place;
                CHECK(isWhole(part, std::min(wanted, part.size)));
                part.size = wanted;
                std::memset(place, part.mark, wanted);
            }
        } else {
            heap.free(part.place);
            parts.erase(parts.begin() + static_cast<ptrdiff_t>(index));
        }
    }
    for (const Part &part : parts) {
        CHECK(isWhole(part, part.size));
        heap.free(part.place);
    }
    CHECK_EQUAL(heap.used(), 0U);
    CHECK(heap.allocate(size - 64) != nullptr); /* all of it is one part again */
    CHECK(heap.allocate(64) == nullptr);
}

/* --- Programs ----------------------------------------------------------------------------------- */

TEST(runsLua) {
    test::start();
    CHECK_EQUAL(runOnce("return 1 + 2"), "3");
    CHECK_EQUAL(runOnce("return 7 / 2 .. ' ' .. 7 // 2 .. ' ' .. 2^10 .. ' ' .. 7 % 3"), "3.5 3 1024.0 1");
    CHECK_EQUAL(runOnce("return ('%5.2f|%d|%s|%x'):format(3.14159, 42, 'hi', 255)"), " 3.14|42|hi|ff");
    CHECK_EQUAL(runOnce("return tostring(1e100) .. ' ' .. tostring(0.1) .. ' ' .. tostring(-1/0)"), "1e+100 0.1 -inf");
    CHECK_EQUAL(runOnce("return tonumber('0x1p4') .. ' ' .. tonumber('0xff') .. ' ' .. tostring(tonumber('abc'))"),
                "16.0 255 nil");
    CHECK_EQUAL(runOnce("local t = {5, 3, 9, 1} table.sort(t) return table.concat(t, ',')"), "1,3,5,9");
    CHECK_EQUAL(runOnce("local s = 0 for i = 1, 100 do s = s + i end return s"), "5050");
    CHECK_EQUAL(runOnce("return (string.gsub('hello world', '%w+', string.upper))"), "HELLO WORLD");
    CHECK_EQUAL(runOnce("return string.rep('ab', 3, '-') .. utf8.char(233, 8364)"), "ab-ab-ab\xc3\xa9\xe2\x82\xac");
    CHECK_EQUAL(runOnce("local ok, text = pcall(error, 'oops') return tostring(ok) .. text"), "falseoops");
    CHECK_EQUAL(runOnce("local c = coroutine.wrap(function(a) local b = coroutine.yield(a + 1) return b * 2 end) "
                        "return c(1) + c(10)"),
                "22");
    CHECK_EQUAL(runOnce("return math.floor(3.7) + math.max(1, 5) + math.tointeger(2.0)"), "10");
    CHECK_EQUAL(runOnce("local x = math.random(10) return x >= 1 and x <= 10"), "true");
    CHECK_EQUAL(runOnce("goto done do return 1 end ::done:: return 'jumped'"), "jumped");
    CHECK_EQUAL(runOnce("local t = setmetatable({}, {__index = function(_, k) return k .. '!' end}) return t.hey"),
                "hey!");
}

TEST(tellsWhereAnErrorIs) {
    test::start();
    CHECK_EQUAL(runOnce("local x = 1\nlocal y = nil\nreturn y.z"),
                "error: script:3: attempt to index a nil value (local 'y')");
    CHECK_EQUAL(runOnce("return +"), "error: script:1: unexpected symbol near '+'");
    CHECK_EQUAL(runOnce("error({})"), "error: unknown error");
}

TEST(scriptsCanDoNoHarm) {
    test::start();
    for (const char *const name :
         {"io", "os", "debug", "package", "require", "dofile", "loadfile", "print", "warn", "string.dump"}) {
        CHECK_EQUAL(runOnce("return tostring(" + std::string(name) + ")"), "nil");
    }
    CHECK_EQUAL(runOnce("return tostring(load('return 5')())"), "5");
    CHECK_EQUAL(runOnce("return (select(2, load('\\27Lua', 'x', 'b')))"),
                "attempt to load a binary chunk (mode is 't')");
    CHECK_EQUAL(runOnce("setmetatable({}, {__gc = function() end})"),
                "error: script:1: bad argument #2 to 'setmetatable' (__gc is not allowed here)");
    CHECK_EQUAL(runOnce("collectgarbage('stop')"),
                "error: script:1: bad argument #1 to 'collectgarbage' (only \"count\" works here)");
    CHECK_EQUAL(runOnce("return collectgarbage() > 1 and collectgarbage('count') < 100"), "true");
}

TEST(stopsScriptsThatRunTooLong) {
    test::start();
    const std::string tooLong = "error: script:1: this ran too long without Wait()";
    CHECK_EQUAL(runOnce("while true do end"), tooLong);
    CHECK_EQUAL(runOnce("while true do pcall(function() while true do end end) end"), tooLong);
    CHECK_EQUAL(runOnce("local function f() pcall(f) f() end f()"), tooLong);
    CHECK_EQUAL(runOnce("while true do coroutine.resume(coroutine.create(function() while true do end end)) end"),
                tooLong);
    /* These do much without many instructions. */
    CHECK_EQUAL(runOnce("local s = ('a'):rep(30) .. 'b' return s:find(('a*'):rep(30) .. 'c')"), tooLong);
    CHECK_EQUAL(runOnce("return ('x'):rep(1e9, '')").substr(0, 6), "error:");
    CHECK_EQUAL(runOnce("return table.concat(setmetatable({}, {__index = function() return '' end}), '', 1, 1e15)"),
                tooLong);
    CHECK_EQUAL(runOnce("table.move({}, 1, 1e15, 2)"), tooLong);
    CHECK_EQUAL(runOnce("table.insert(setmetatable({}, {__len = function() return 1e15 // 1 | 0 end}), 1, 1)"),
                tooLong);
    CHECK_EQUAL(runOnce("local s = ('a'):rep(50000) for i = 1, 1e9 do s:find(('a'):rep(20000) .. 'b', 1, true) end"),
                tooLong);

    Script script;
    CHECK_EQUAL(script.run("while true do end"), tooLong);
    CHECK_EQUAL(script.run("return 'fine again'"), "fine again");
}

TEST(stopsScriptsThatTakeTooLong) {
    test::start();
    Script script;
    lua_State *const state = script.state();
    char error[64];
    CHECK(runLua(
        state,
        [](lua_State *lua) {
            lua_register(lua, "sleep", [](lua_State *) {
                test::game.clock += 1000;
                return 0;
            });
            return 0;
        },
        nullptr, error));
    CHECK_EQUAL(script.run("for i = 1, 100 do sleep() end return 'done'"), "done");
    CHECK_EQUAL(script.run("while true do sleep() end"), "error: script:1: this ran too long without Wait()");
}

TEST(limitsTheMemoryOfAScript) {
    test::start();
    Script script(0x20000);
    CHECK_EQUAL(script.run("local t = {} for i = 1, 1e9 do t[i] = i end"), "error: not enough memory");
    CHECK_EQUAL(script.run("local s = 'x' while true do s = s .. s end"), "error: not enough memory");
    CHECK_EQUAL(script.run("return 'fine again'"), "fine again");
    CHECK(luaMemoryOf(script.state()) <= 0x20000U);
    CHECK(openLua(1000) == nullptr);
}

/* The stack of a program cannot grow at the limit, even when there is a lot that nobody uses. */
TEST(cleansUpBeforeTheLimit) {
    test::start();
    constexpr int most = 0x20000;
    Script script(most);
    CHECK_EQUAL(script.run("kept = {} for i = 1, 700 do kept[i] = {i} end return #kept"), "700");
    std::string wrong;
    for (int run = 0; run < 3000 && wrong.empty(); run++) {
        const std::string answer =
            script.run("local function deep(n) if n == 0 then return 0 end return 1 + deep(n - 1) end "
                       "for i = 1, 60 do local t = {i, i} end "
                       "return coroutine.wrap(function() return deep(60) end)()");
        if (answer != "60") {
            wrong = answer;
        }
    }
    CHECK_EQUAL(wrong, "");
    CHECK_EQUAL(script.run("return #kept"), "700");
}

TEST(stopsCallsThatGoTooDeep) {
    test::start();
    CHECK_EQUAL(Script(0x200000).run("local function f() return 1 + f() end return f()"),
                "error: script:1: stack overflow");
    CHECK(runOnce("local function f(s) return (s:gsub('.', f)) end return f('a')").find("C stack overflow") !=
          std::string::npos);
    CHECK(runOnce("return load(('('):rep(5000) .. '1' .. (')'):rep(5000))() ").substr(0, 6) == "error:");
    CHECK(runOnce("local t = setmetatable({}, {}) getmetatable(t).__index = t return t.x").find("loop") !=
          std::string::npos);
}

TEST(hasManyProgramsAndGivesTheirMemoryBack) {
    test::start();
    for (int round = 0; round < 3; round++) {
        std::vector<lua_State *> states;
        while (lua_State *const state = openLua(0x10000)) {
            states.push_back(state);
        }
        CHECK_EQUAL(states.size(), 48U);
        for (lua_State *const state : states) {
            closeLua(state);
        }
    }
    closeLua(nullptr);
    CHECK_EQUAL(luaMemoryOf(nullptr), 0U);
}

TEST(runsOneProgramAtATime) {
    test::start();
    Script script;
    char error[64];
    const auto tryAgain = [](lua_State *state) {
        char inner[64];
        CHECK(isLuaRunning());
        CHECK(!runLua(state, [](lua_State *) { return 0; }, nullptr, inner));
        return 0;
    };
    CHECK(!isLuaRunning());
    CHECK(runLua(script.state(), tryAgain, nullptr, error));
    CHECK(!isLuaRunning());
}

TEST(keepsTheGamesModeForNumbers) {
    test::start();
    constexpr uint16_t ofGame = 0x27f;
    static uint16_t seen = 0;
    const uint16_t before = libc::setNumberMode(ofGame);
    static constexpr auto look = +[](lua_State *) {
        seen = libc::setNumberMode(ofGame);
        return 0;
    };
    Script script;
    char error[64];
    const auto add = [](lua_State *state) {
        lua_register(state, "look", gameFunction<look>);
        lua_register(state, "fail", gameFunction<+[](lua_State *inner) { return luaL_error(inner, "no"); }>);
        return 0;
    };
    CHECK(runLua(script.state(), add, nullptr, error));
    CHECK_EQUAL(script.run("look() pcall(fail) return 10^-5 == 1e-5 and math.exp(100) == 2.6881171418161356e43"),
                "true");
    CHECK_EQUAL(seen, ofGame);
    CHECK_EQUAL(script.run("fail()"), "error: script:1: no");
    CHECK_EQUAL(libc::setNumberMode(before), ofGame);
}

TEST(jumpsAndUsesAnotherStack) {
    static libc::JumpPlace place;
    static volatile int count = 0;
    count = 0;
    if (libc::olSaveJump(&place) < 3) {
        count = count + 1;
        libc::olJump(&place, count);
    }
    CHECK_EQUAL(static_cast<int>(count), 3);

    alignas(16) static uint8_t stack[0x4000];
    static uintptr_t where = 0;
    libc::olRunOnStack(
        [](void *data, void *) __attribute__((no_sanitize("address"))) {
            volatile int here = 5;
            where = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
            *static_cast<int *>(data) = here;
        },
        const_cast<int *>(&count), stack + sizeof stack);
    CHECK_EQUAL(static_cast<int>(count), 5);
    CHECK(where > reinterpret_cast<uintptr_t>(stack) && where < reinterpret_cast<uintptr_t>(stack + sizeof stack));
}
