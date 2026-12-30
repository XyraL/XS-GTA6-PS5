#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace ol::loader {

/*
 * A piece of code to look for, where some of the bytes may be anything:
 *
 *     constexpr CodePattern start("55 48 89 e5 e8 ?? ?? ?? ??");
 */
class CodePattern {
  public:
    static constexpr size_t mostBytes = 160;

    explicit consteval CodePattern(std::string_view text) {
        for (size_t i = 0; i < text.size();) {
            if (text[i] == ' ') {
                i++;
                continue;
            }
            isAny_[size_] = text[i] == '?';
            bytes_[size_] = isAny_[size_] ? uint8_t{0} : static_cast<uint8_t>(digit(text[i]) * 16 + digit(text[i + 1]));
            size_++;
            i += 2;
        }
    }

    [[nodiscard]] constexpr size_t size() const { return size_; }

    /* At the start of this code. */
    [[nodiscard]] bool fits(std::span<const uint8_t> code) const;

    /* The first place in the code at `from` or after it. */
    [[nodiscard]] std::optional<size_t> find(std::span<const uint8_t> code, size_t from = 0) const;

  private:
    static void notADigit();

    static consteval int digit(char character) {
        if (character >= '0' && character <= '9') {
            return character - '0';
        }
        if (character >= 'a' && character <= 'f') {
            return character - 'a' + 10;
        }
        notADigit(); /* stops the compiler */
        return 0;
    }

    std::array<uint8_t, mostBytes> bytes_ = {};
    std::array<bool, mostBytes> isAny_ = {};
    size_t size_ = 0;
};

} // namespace ol::loader
