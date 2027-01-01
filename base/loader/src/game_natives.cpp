#include "ol_loader/game_natives.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <span>

#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

using Code = std::span<const uint8_t>;

constexpr std::array<uint8_t, 4> compareCount = {0x83, 0x7f, 0x10, 0x00}; /* cmp dword [rdi+0x10], 0 */
constexpr std::array<uint8_t, 4> functionStart = {0x55, 0x48, 0x89, 0xe5};
constexpr size_t mostBefore = 0x60; /* from the start of the function to the compare */

template <size_t size> bool isAt(Code code, size_t at, const std::array<uint8_t, size> &bytes) {
    return at + size <= code.size() && std::ranges::equal(code.subspan(at, size), bytes);
}

template <typename T> T valueAt(Code code, size_t at) {
    T value = {};
    std::memcpy(&value, &code[at], sizeof value);
    return value;
}

/* Where the jump for a negative count goes, looking past a few register moves. */
std::optional<size_t> negativeBranch(Code code, size_t at) {
    constexpr int mostMoves = 4;
    constexpr size_t longestJump = 6;
    for (int i = 0; i < mostMoves && at + longestJump <= code.size(); i++) {
        const uint8_t first = code[at];
        const uint8_t second = code[at + 1];
        int64_t target = -1;
        if (first == 0x78) { /* js, short */
            target = static_cast<int64_t>(at) + 2 + valueAt<int8_t>(code, at + 1);
        } else if (first == 0x0f && second == 0x88) { /* js */
            target = static_cast<int64_t>(at) + 6 + valueAt<int32_t>(code, at + 2);
        }
        if (target >= 0) {
            return target < static_cast<int64_t>(code.size()) ? std::optional(static_cast<size_t>(target))
                                                              : std::nullopt;
        }
        const bool isMove = (first == 0x48 || first == 0x49 || first == 0x4c || first == 0x4d) && second == 0x89;
        const uint8_t operands = code[at + 2];
        if (isMove && operands >= 0xc0) { /* between registers */
            at += 3;
        } else if (isMove && (operands & 0xc7U) == 0x45) { /* onto the stack */
            at += 4;
        } else {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

/* The id in the code for a negative count: mov rax, [context]; movabs rcx, id; mov rax, [rax]; mov [rax], rcx. */
std::optional<uint64_t> idAt(Code code, size_t at) {
    constexpr size_t longest = 24;
    if (at + longest > code.size() || (code[at] != 0x48 && code[at] != 0x49) || code[at + 1] != 0x8b) {
        return std::nullopt;
    }
    const uint8_t operands = code[at + 2];
    if (operands == 0x04 && code[at + 3] == 0x24) {
        at += 4;
    } else if (operands >= 0x40 && operands <= 0x7f) {
        at += 4;
    } else if (operands <= 0x3f) {
        at += 3;
    } else {
        return std::nullopt;
    }
    if (code[at] != 0x48 || code[at + 1] != 0xb9) {
        return std::nullopt;
    }
    const auto id = valueAt<uint64_t>(code, at + 2);
    at += 2 + sizeof id;
    constexpr std::array<uint8_t, 3> follow = {0x48, 0x8b, 0x00};
    constexpr std::array<uint8_t, 3> store = {0x48, 0x89, 0x08};
    at += isAt(code, at, follow) ? follow.size() : 0;
    return isAt(code, at, store) ? std::optional(id) : std::nullopt;
}

/* The start of the function that has the compare. A very short one has it as its first instruction. */
size_t startOf(Code code, size_t compare) {
    constexpr uint8_t filler = 0xcc;
    for (size_t before = functionStart.size(); before <= mostBefore && before <= compare; before++) {
        if (code[compare - before] == filler && code[compare - before + 1] == filler) {
            break; /* between two functions */
        }
        if (isAt(code, compare - before, functionStart)) {
            return compare - before;
        }
    }
    return compare;
}

} // namespace

std::vector<GameNative> findNatives(const Process &process, uint64_t start, uint64_t end) {
    constexpr size_t pieceSize = 0x100000;
    constexpr size_t after = 0x8000; /* the longest way from the compare to the id */
    std::vector<GameNative> natives;
    std::vector<uint8_t> bytes;
    for (uint64_t place = start; place < end; place += pieceSize) {
        const uint64_t first = place - std::min<uint64_t>(place - start, mostBefore);
        const uint64_t last = std::min<uint64_t>(place + pieceSize + after, end);
        bytes.resize(last - first);
        if (!process.readBytes(first, bytes)) {
            log("mods: the code at ", Hex{first}, " cannot be read");
            continue;
        }
        const Code code(bytes);
        const size_t from = place - first;
        for (size_t at = from; at + compareCount.size() <= code.size() && at < from + pieceSize; at++) {
            const void *const next = std::memchr(&code[at], compareCount[0], code.size() - at);
            if (!next) {
                break;
            }
            at = static_cast<size_t>(static_cast<const uint8_t *>(next) - code.data());
            if (at >= from + pieceSize || !isAt(code, at, compareCount)) {
                continue;
            }
            const auto branch = negativeBranch(code, at + compareCount.size());
            if (const auto id = branch ? idAt(code, *branch) : std::nullopt) {
                natives.push_back({.id = *id, .handler = first + startOf(code, at)});
            }
        }
    }
    std::ranges::stable_sort(natives, {}, &GameNative::id);
    const auto twice = std::ranges::unique(natives, {}, &GameNative::id);
    natives.erase(twice.begin(), twice.end());
    return natives;
}

uint64_t handlerOf(const std::vector<GameNative> &natives, uint64_t id) {
    const auto found = std::ranges::lower_bound(natives, id, {}, &GameNative::id);
    return found != natives.end() && found->id == id ? found->handler : 0;
}

} // namespace ol::loader
