#include "ol_loader/signature.hpp"

#include <algorithm>

/* The arithmetic follows TweetNaCl (public domain), which is small and well known. It only checks signatures, so there
 * is no secret here that the time it takes could tell. */
// NOLINTBEGIN(*-magic-numbers,bugprone-easily-swappable-parameters)

namespace ol::loader {

namespace {

/* --- SHA-512 --- */

constexpr uint64_t roundNumbers[80] = {
    0x428a2f98d728ae22U, 0x7137449123ef65cdU, 0xb5c0fbcfec4d3b2fU, 0xe9b5dba58189dbbcU, 0x3956c25bf348b538U,
    0x59f111f1b605d019U, 0x923f82a4af194f9bU, 0xab1c5ed5da6d8118U, 0xd807aa98a3030242U, 0x12835b0145706fbeU,
    0x243185be4ee4b28cU, 0x550c7dc3d5ffb4e2U, 0x72be5d74f27b896fU, 0x80deb1fe3b1696b1U, 0x9bdc06a725c71235U,
    0xc19bf174cf692694U, 0xe49b69c19ef14ad2U, 0xefbe4786384f25e3U, 0x0fc19dc68b8cd5b5U, 0x240ca1cc77ac9c65U,
    0x2de92c6f592b0275U, 0x4a7484aa6ea6e483U, 0x5cb0a9dcbd41fbd4U, 0x76f988da831153b5U, 0x983e5152ee66dfabU,
    0xa831c66d2db43210U, 0xb00327c898fb213fU, 0xbf597fc7beef0ee4U, 0xc6e00bf33da88fc2U, 0xd5a79147930aa725U,
    0x06ca6351e003826fU, 0x142929670a0e6e70U, 0x27b70a8546d22ffcU, 0x2e1b21385c26c926U, 0x4d2c6dfc5ac42aedU,
    0x53380d139d95b3dfU, 0x650a73548baf63deU, 0x766a0abb3c77b2a8U, 0x81c2c92e47edaee6U, 0x92722c851482353bU,
    0xa2bfe8a14cf10364U, 0xa81a664bbc423001U, 0xc24b8b70d0f89791U, 0xc76c51a30654be30U, 0xd192e819d6ef5218U,
    0xd69906245565a910U, 0xf40e35855771202aU, 0x106aa07032bbd1b8U, 0x19a4c116b8d2d0c8U, 0x1e376c085141ab53U,
    0x2748774cdf8eeb99U, 0x34b0bcb5e19b48a8U, 0x391c0cb3c5c95a63U, 0x4ed8aa4ae3418acbU, 0x5b9cca4f7763e373U,
    0x682e6ff3d6b2b8a3U, 0x748f82ee5defb2fcU, 0x78a5636f43172f60U, 0x84c87814a1f0ab72U, 0x8cc702081a6439ecU,
    0x90befffa23631e28U, 0xa4506cebde82bde9U, 0xbef9a3f7b2c67915U, 0xc67178f2e372532bU, 0xca273eceea26619cU,
    0xd186b8c721c0c207U, 0xeada7dd6cde0eb1eU, 0xf57d4f7fee6ed178U, 0x06f067aa72176fbaU, 0x0a637dc5a2c898a6U,
    0x113f9804bef90daeU, 0x1b710b35131c471bU, 0x28db77f523047d84U, 0x32caab7b40c72493U, 0x3c9ebe0a15c9bebcU,
    0x431d67c49c100d4cU, 0x4cc5d4becb3e42b6U, 0x597f299cfc657e2aU, 0x5fcb6fab3ad6faecU, 0x6c44198c4a475817U,
};

class Sha512 {
  public:
    void add(std::span<const uint8_t> bytes) {
        for (const uint8_t byte : bytes) {
            block_[size_++ % sizeof block_] = byte;
            if (size_ % sizeof block_ == 0) {
                mix();
            }
        }
    }

    std::array<uint8_t, 64> end() {
        const uint64_t bits = size_ * 8;
        constexpr uint8_t first[] = {0x80};
        constexpr uint8_t none[] = {0};
        add(first);
        while (size_ % sizeof block_ != sizeof block_ - 16) {
            add(none);
        }
        for (int i = 0; i < 8; i++) { /* the length has 16 bytes, and nothing here is that long */
            add(none);
        }
        for (int i = 7; i >= 0; i--) {
            const uint8_t part[] = {static_cast<uint8_t>(bits >> (8 * i))};
            add(part);
        }
        std::array<uint8_t, 64> out = {};
        for (size_t i = 0; i < out.size(); i++) {
            out[i] = static_cast<uint8_t>(state_[i / 8] >> (56 - (8 * (i % 8))));
        }
        return out;
    }

  private:
    static uint64_t turn(uint64_t value, int by) { return (value >> by) | (value << (64 - by)); }

    void mix() {
        uint64_t words[80];
        for (int i = 0; i < 16; i++) {
            words[i] = 0;
            for (int j = 0; j < 8; j++) {
                words[i] = (words[i] << 8U) | block_[(i * 8) + j];
            }
        }
        for (int i = 16; i < 80; i++) {
            const uint64_t a = words[i - 15];
            const uint64_t b = words[i - 2];
            words[i] = words[i - 16] + (turn(a, 1) ^ turn(a, 8) ^ (a >> 7U)) + words[i - 7] +
                       (turn(b, 19) ^ turn(b, 61) ^ (b >> 6U));
        }
        std::array<uint64_t, 8> s = state_;
        for (int i = 0; i < 80; i++) {
            const uint64_t first = s[7] + (turn(s[4], 14) ^ turn(s[4], 18) ^ turn(s[4], 41)) +
                                   ((s[4] & s[5]) ^ (~s[4] & s[6])) + roundNumbers[i] + words[i];
            const uint64_t second =
                (turn(s[0], 28) ^ turn(s[0], 34) ^ turn(s[0], 39)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
            s = {first + second, s[0], s[1], s[2], s[3] + first, s[4], s[5], s[6]};
        }
        for (size_t i = 0; i < s.size(); i++) {
            state_[i] += s[i];
        }
    }

    std::array<uint64_t, 8> state_ = {
        0x6a09e667f3bcc908U, 0xbb67ae8584caa73bU, 0x3c6ef372fe94f82bU, 0xa54ff53a5f1d36f1U,
        0x510e527fade682d1U, 0x9b05688c2b3e6c1fU, 0x1f83d9abfb41bd6bU, 0x5be0cd19137e2179U,
    };
    uint8_t block_[128] = {};
    uint64_t size_ = 0;
};

/* --- Numbers modulo 2^255 - 19, in 16 parts of 16 bits --- */

using Field = std::array<int64_t, 16>;

constexpr Field zero = {};
constexpr Field one = {1};
constexpr Field edwards = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                           0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
constexpr Field twiceEdwards = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                                0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
constexpr Field baseX = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                         0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr Field baseY = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                         0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
constexpr Field rootOfMinusOne = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                                  0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

void carry(Field &value) {
    for (size_t i = 0; i < value.size(); i++) {
        value[i] += int64_t{1} << 16U;
        const int64_t over = value[i] >> 16U;
        if (i < 15) {
            value[i + 1] += over - 1;
        } else {
            value[0] += 38 * (over - 1);
        }
        value[i] -= over * 65536;
    }
}

Field sum(const Field &a, const Field &b) {
    Field out;
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = a[i] + b[i];
    }
    return out;
}

Field difference(const Field &a, const Field &b) {
    Field out;
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = a[i] - b[i];
    }
    return out;
}

Field product(const Field &a, const Field &b) {
    std::array<int64_t, 31> wide = {};
    for (size_t i = 0; i < 16; i++) {
        for (size_t j = 0; j < 16; j++) {
            wide[i + j] += a[i] * b[j];
        }
    }
    Field out;
    for (size_t i = 0; i < 16; i++) {
        out[i] = wide[i] + (i < 15 ? 38 * wide[i + 16] : 0);
    }
    carry(out);
    carry(out);
    return out;
}

std::array<uint8_t, 32> pack(const Field &value) {
    Field whole = value;
    carry(whole);
    carry(whole);
    carry(whole);
    for (int round = 0; round < 2; round++) {
        Field less;
        less[0] = whole[0] - 0xffed;
        for (size_t i = 1; i < 15; i++) {
            less[i] = whole[i] - 0xffff - ((less[i - 1] >> 16U) & 1);
            less[i - 1] &= 0xffff;
        }
        less[15] = whole[15] - 0x7fff - ((less[14] >> 16U) & 1);
        const bool isNegative = ((less[15] >> 16U) & 1) != 0;
        less[14] &= 0xffff;
        if (!isNegative) {
            whole = less;
        }
    }
    std::array<uint8_t, 32> out;
    for (size_t i = 0; i < 16; i++) {
        out[2 * i] = static_cast<uint8_t>(whole[i] & 0xff);
        out[(2 * i) + 1] = static_cast<uint8_t>(whole[i] >> 8U);
    }
    return out;
}

Field unpack(std::span<const uint8_t, 32> bytes) {
    Field out;
    for (size_t i = 0; i < 16; i++) {
        out[i] = bytes[2 * i] + (int64_t{bytes[(2 * i) + 1]} << 8U);
    }
    out[15] &= 0x7fff;
    return out;
}

bool isSame(const Field &a, const Field &b) {
    return pack(a) == pack(b);
}

bool isOdd(const Field &value) {
    return (pack(value)[0] & 1U) != 0;
}

Field inverse(const Field &value) {
    Field out = value;
    for (int i = 253; i >= 0; i--) {
        out = product(out, out);
        if (i != 2 && i != 4) {
            out = product(out, value);
        }
    }
    return out;
}

/* value^((p - 5) / 8) */
Field rootPower(const Field &value) {
    Field out = value;
    for (int i = 250; i >= 0; i--) {
        out = product(out, out);
        if (i != 1) {
            out = product(out, value);
        }
    }
    return out;
}

/* --- Points of the curve --- */

using Point = std::array<Field, 4>; /* x, y, z and x * y */

constexpr Point nowhere = {zero, one, one, zero};

Point sum(const Point &p, const Point &q) {
    const Field a = product(difference(p[1], p[0]), difference(q[1], q[0]));
    const Field b = product(sum(p[0], p[1]), sum(q[0], q[1]));
    const Field c = product(product(p[3], q[3]), twiceEdwards);
    const Field half = product(p[2], q[2]);
    const Field d = sum(half, half);
    const Field e = difference(b, a);
    const Field f = difference(d, c);
    const Field g = sum(d, c);
    const Field h = sum(b, a);
    return {product(e, f), product(h, g), product(g, f), product(e, h)};
}

Point times(Point point, std::span<const uint8_t, 32> number) {
    Point out = nowhere;
    for (int i = 255; i >= 0; i--) {
        out = sum(out, out);
        if (((number[i / 8] >> (i & 7)) & 1U) != 0) {
            out = sum(out, point);
        }
    }
    return out;
}

std::array<uint8_t, 32> pack(const Point &point) {
    const Field z = inverse(point[2]);
    std::array<uint8_t, 32> out = pack(product(point[1], z));
    out[31] ^= static_cast<uint8_t>(isOdd(product(point[0], z)) ? 0x80 : 0);
    return out;
}

/* The one on the other side of the curve. Returns false when there is none. */
bool unpackNegative(std::span<const uint8_t, 32> bytes, Point &out) {
    out[2] = one;
    out[1] = unpack(bytes);
    const Field square = product(out[1], out[1]);
    const Field above = difference(square, one);
    const Field below = sum(one, product(square, edwards));
    const Field below2 = product(below, below);
    const Field below4 = product(below2, below2);
    const Field below6 = product(below4, below2);
    const Field power = rootPower(product(product(below6, above), below));
    out[0] = product(product(product(product(power, above), below), below), below);
    if (!isSame(product(product(out[0], out[0]), below), above)) {
        out[0] = product(out[0], rootOfMinusOne);
    }
    if (!isSame(product(product(out[0], out[0]), below), above)) {
        return false;
    }
    if (isOdd(out[0]) == ((bytes[31] >> 7U) != 0)) {
        out[0] = difference(zero, out[0]);
    }
    out[3] = product(out[0], out[1]);
    return true;
}

/* --- Numbers modulo the order of the curve --- */

constexpr int64_t order[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7,
                               0xa2, 0xde, 0xf9, 0xde, 0x14, 0,    0,    0,    0,    0,    0,
                               0,    0,    0,    0,    0,    0,    0,    0,    0,    0x10};

std::array<uint8_t, 32> reduce(const std::array<uint8_t, 64> &number) {
    int64_t x[64];
    std::ranges::copy(number, x);
    for (int i = 63; i >= 32; i--) {
        int64_t over = 0;
        int j = i - 32;
        for (; j < i - 12; j++) {
            x[j] += over - (16 * x[i] * order[j - (i - 32)]);
            over = (x[j] + 128) >> 8U;
            x[j] -= over * 256;
        }
        x[j] += over;
        x[i] = 0;
    }
    int64_t over = 0;
    for (int j = 0; j < 32; j++) {
        x[j] += over - ((x[31] >> 4U) * order[j]);
        over = x[j] >> 8U;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; j++) {
        x[j] -= over * order[j];
    }
    std::array<uint8_t, 32> out;
    for (int i = 0; i < 32; i++) {
        x[i + 1] += x[i] >> 8U;
        out[i] = static_cast<uint8_t>(x[i] & 255);
    }
    return out;
}

/* There is only one way to write a signature, as others could be made from it otherwise. */
bool isReduced(std::span<const uint8_t, 32> number) {
    for (int i = 31; i >= 0; i--) {
        if (number[i] != order[i]) {
            return number[i] < order[i];
        }
    }
    return false;
}

} // namespace

bool isSigned(std::string_view text, const Signature &signature, const PublicKey &key) {
    const std::span all(signature);
    const auto point = all.first<32>();
    const auto number = all.last<32>();
    Point owner;
    if (!isReduced(number) || !unpackNegative(key, owner)) {
        return false;
    }
    Sha512 hash;
    hash.add(point);
    hash.add(key);
    hash.add({reinterpret_cast<const uint8_t *>(text.data()), text.size()});
    const Point base = {baseX, baseY, one, product(baseX, baseY)};
    const Point found = sum(times(owner, reduce(hash.end())), times(base, number));
    return std::ranges::equal(pack(found), point);
}

} // namespace ol::loader

// NOLINTEND(*-magic-numbers,bugprone-easily-swappable-parameters)
