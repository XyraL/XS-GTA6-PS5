#include "check.hpp"

#include "ol_loader/game_natives.hpp"

#include <cstring>
#include <string>

using namespace ol;
using namespace ol::loader;

namespace {

/* The code of a game, as far as this matters. */
class FakeCode {
  public:
    explicit FakeCode(size_t size) : bytes_(size, 0x90) {}

    void put(size_t place, const std::string &text) {
        for (size_t i = 0; i < text.size(); i += 3) {
            bytes_[place++] = static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16));
        }
    }

    template <typename T> void putValue(size_t place, T value) { std::memcpy(&bytes_[place], &value, sizeof value); }

    /* push rbp; mov rbp, rsp; push rbx; push rax; cmp; mov rbx, rdi; js error */
    void putLong(size_t place, size_t error, uint64_t id) {
        put(place, "55 48 89 e5 53 50 83 7f 10 00 48 89 fb 0f 88");
        putValue(place + 15, static_cast<int32_t>(error - (place + 19)));
        put(error, "48 8b 03 48 b9");
        putValue(error + 5, id);
        put(error + 13, "48 89 08");
    }

    [[nodiscard]] uint64_t address(size_t place) const { return reinterpret_cast<uint64_t>(bytes_.data()) + place; }

    [[nodiscard]] std::vector<GameNative> find() const {
        return findNatives(Process(1), address(0), address(bytes_.size()));
    }

  private:
    std::vector<uint8_t> bytes_;
};

} // namespace

TEST(findsTheFunctionsForScripts) {
    FakeCode code(0x2000);
    code.putLong(0x100, 0x800, 0x9999999999999999);
    /* A short one, which has the way for a negative count behind it, and saves a register on its stack. */
    code.put(0x1000,
             "55 48 89 e5 41 56 53 83 7f 10 00 48 89 7d e8 78 02 5d c3 48 8b 45 e8 48 b9 01 00 00 00 00 00 00 10 "
             "48 8b 00 48 89 08");
    /* One without anything before the compare, right after another function. */
    code.put(0x1100,
             "55 48 89 e5 5d c3 cc cc cc cc cc cc cc cc cc cc 83 7f 10 00 78 01 c3 48 8b 07 48 b9 02 00 00 00 00 00 "
             "00 20 48 89 08");
    const std::vector<GameNative> natives = code.find();
    CHECK_EQUAL(natives.size(), 3U);
    CHECK_EQUAL(natives[0].id, 0x1000000000000001U);
    CHECK_EQUAL(natives[0].handler, code.address(0x1000));
    CHECK_EQUAL(natives[1].id, 0x2000000000000002U);
    CHECK_EQUAL(natives[1].handler, code.address(0x1110));
    CHECK_EQUAL(natives[2].id, 0x9999999999999999U);
    CHECK_EQUAL(natives[2].handler, code.address(0x100));
}

/* The code is read in pieces, and a function can be in two of them. */
TEST(findsFunctionsBetweenTwoPieces) {
    FakeCode code(0x208000);
    code.putLong(0xffffc, 0x100200, 1);
    code.putLong(0x1fff0, 0x20100, 2);
    code.putLong(0x1ffffa, 0x207000, 3);
    const std::vector<GameNative> natives = code.find();
    CHECK_EQUAL(natives.size(), 3U);
    CHECK_EQUAL(natives[0].handler, code.address(0xffffc));
    CHECK_EQUAL(natives[2].handler, code.address(0x1ffffa));
}

TEST(findsOneFunctionById) {
    const std::vector<GameNative> natives = {{.id = 2, .handler = 0x10}, {.id = 7, .handler = 0x20}};
    CHECK_EQUAL(handlerOf(natives, 7), 0x20U);
    CHECK_EQUAL(handlerOf(natives, 2), 0x10U);
    CHECK_EQUAL(handlerOf(natives, 5), 0U);
    CHECK_EQUAL(handlerOf(natives, 9), 0U);
    CHECK_EQUAL(handlerOf({}, 9), 0U);
}

TEST(leavesOtherCodeAlone) {
    FakeCode code(0x1000);
    code.put(0x100, "83 7f 10 00 74 10");                         /* another jump */
    code.put(0x200, "83 7f 10 00 78 02 90 90 48 8b 07 48 b9 01"); /* no store */
    code.put(0x300, "83 7f 10 00 0f 88 00 00 00 f0");             /* far outside */
    code.put(0xffc, "83 7f 10 00");
    CHECK(code.find().empty());
}
