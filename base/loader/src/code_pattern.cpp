#include "ol_loader/code_pattern.hpp"

#include <cstring>

namespace ol::loader {

bool CodePattern::fits(std::span<const uint8_t> code) const {
    if (code.size() < size_) {
        return false;
    }
    for (size_t i = 0; i < size_; i++) {
        if (!isAny_[i] && code[i] != bytes_[i]) {
            return false;
        }
    }
    return true;
}

std::optional<size_t> CodePattern::find(std::span<const uint8_t> code, size_t from) const {
    while (from + size_ <= code.size()) {
        const void *const next = std::memchr(&code[from], bytes_[0], code.size() - size_ + 1 - from);
        if (!next) {
            break;
        }
        const auto place = static_cast<size_t>(static_cast<const uint8_t *>(next) - code.data());
        if (fits(code.subspan(place))) {
            return place;
        }
        from = place + 1;
    }
    return std::nullopt;
}

} // namespace ol::loader
