#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace ol::loader {

using PublicKey = std::array<uint8_t, 32>;
using Signature = std::array<uint8_t, 64>;

/* Whether the owner of the key has signed exactly this text (Ed25519, RFC 8032). */
bool isSigned(std::string_view text, const Signature &signature, const PublicKey &key);

} // namespace ol::loader
