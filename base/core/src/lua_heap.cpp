#include "core/lua_heap.hpp"

namespace ol {

/* Places are counted in units, and 0 is none: the memory begins with a block that is never free. */
struct LuaHeap::Block {
    uint32_t units : 31;
    uint32_t isUsed : 1;
    uint32_t unitsBefore;
    /* Only while it is free. The memory of a part begins here. */
    uint32_t next;
    uint32_t previous;
};

namespace {

constexpr size_t headSize = 8;

int32_t highestBit(uint32_t number) {
    constexpr int32_t last = 31;
    return last - __builtin_clz(number);
}

/* Up to 16 units each size has a list, and from there on there are 8 for each doubling. */
constexpr uint32_t exactUnits = 16;
constexpr int32_t firstDoubling = 4;
constexpr int32_t stepBits = 3;

int32_t binOf(uint32_t units) {
    if (units < exactUnits) {
        return static_cast<int32_t>(units);
    }
    const int32_t doubling = highestBit(units);
    const auto step = static_cast<int32_t>(units >> (doubling - stepBits)) & ((1 << stepBits) - 1);
    return static_cast<int32_t>(exactUnits) + ((doubling - firstDoubling) << stepBits) + step;
}

} // namespace

LuaHeap::Block *LuaHeap::at(uint32_t place) const {
    static_assert(sizeof(Block) == unit);
    return reinterpret_cast<Block *>(memory_ + (place * unit) - headSize);
}

uint32_t LuaHeap::placeOf(const Block *block) const {
    return static_cast<uint32_t>((reinterpret_cast<const uint8_t *>(block) + headSize - memory_) / unit);
}

LuaHeap::Block *LuaHeap::after(const Block *block) const {
    return at(placeOf(block) + block->units);
}

void LuaHeap::setSize(Block *block, uint32_t units, bool isUsed) {
    block->units = units;
    block->isUsed = isUsed ? 1 : 0;
    after(block)->unitsBefore = units;
}

/* The block at place 1 begins 8 bytes before the second unit. One more block of 1 unit at the end is never free. */
void LuaHeap::reset(void *memory, size_t size) {
    memory_ = static_cast<uint8_t *>(memory);
    units_ = static_cast<uint32_t>(size / unit);
    used_ = 0;
    for (uint32_t &bin : bins_) {
        bin = 0;
    }
    for (uint64_t &word : filled_) {
        word = 0;
    }
    Block *const first = at(1);
    first->unitsBefore = 0;
    setSize(first, units_ - 2, false);
    Block *const last = after(first);
    last->units = 0;
    last->isUsed = 1;
    link(first);
}

void LuaHeap::link(Block *block) {
    const int32_t bin = binOf(block->units);
    const uint32_t place = placeOf(block);
    block->next = bins_[bin];
    block->previous = 0;
    if (block->next != 0) {
        at(block->next)->previous = place;
    }
    bins_[bin] = place;
    filled_[bin / bitsPerWord] |= uint64_t{1} << (bin % bitsPerWord);
}

void LuaHeap::unlink(Block *block) {
    const int32_t bin = binOf(block->units);
    if (block->next != 0) {
        at(block->next)->previous = block->previous;
    }
    if (block->previous != 0) {
        at(block->previous)->next = block->next;
        return;
    }
    bins_[bin] = block->next;
    if (block->next == 0) {
        filled_[bin / bitsPerWord] &= ~(uint64_t{1} << (bin % bitsPerWord));
    }
}

LuaHeap::Block *LuaHeap::find(uint32_t units) {
    /* Everything in the next list is large enough. In its own one, only the first is looked at. */
    int32_t bin = binOf(units);
    if (bins_[bin] != 0 && at(bins_[bin])->units >= units) {
        return at(bins_[bin]);
    }
    bin++;
    for (int32_t word = bin / bitsPerWord; word < binCount / bitsPerWord; word++) {
        const uint64_t from = word == bin / bitsPerWord ? ~uint64_t{0} << (bin % bitsPerWord) : ~uint64_t{0};
        const uint64_t bits = filled_[word] & from;
        if (bits != 0) {
            return at(bins_[(word * bitsPerWord) + __builtin_ctzll(bits)]);
        }
    }
    return nullptr;
}

void LuaHeap::trim(Block *block, uint32_t units) {
    if (block->units <= units) {
        return;
    }
    const uint32_t rest = block->units - units;
    setSize(block, units, true);
    Block *const free = after(block);
    setSize(free, rest, true);
    release(free);
}

/* It becomes one with what is free around it. */
void LuaHeap::release(Block *block) {
    uint32_t units = block->units;
    Block *const next = after(block);
    if (next->isUsed == 0) {
        unlink(next);
        units += next->units;
    }
    if (block->unitsBefore != 0) {
        Block *const before = at(placeOf(block) - block->unitsBefore);
        if (before->isUsed == 0) {
            unlink(before);
            units += before->units;
            block = before;
        }
    }
    setSize(block, units, false);
    link(block);
}

void *LuaHeap::allocate(size_t size) {
    if (size > units_ * unit) {
        return nullptr;
    }
    const auto units = static_cast<uint32_t>((size + headSize + unit - 1) / unit);
    Block *const block = find(units);
    if (!block) {
        return nullptr;
    }
    unlink(block);
    block->isUsed = 1;
    trim(block, units);
    used_ += block->units * unit;
    return &block->next;
}

void LuaHeap::free(void *part) {
    if (part) {
        auto *const block = reinterpret_cast<Block *>(static_cast<uint8_t *>(part) - headSize);
        used_ -= block->units * unit;
        release(block);
    }
}

void *LuaHeap::resize(void *part, size_t size) {
    if (!part) {
        return allocate(size);
    }
    if (size > units_ * unit) {
        return nullptr;
    }
    auto *const block = reinterpret_cast<Block *>(static_cast<uint8_t *>(part) - headSize);
    const auto units = static_cast<uint32_t>((size + headSize + unit - 1) / unit);
    const uint32_t before = block->units;
    Block *const next = after(block);
    if (units > before && next->isUsed == 0 && before + next->units >= units) {
        unlink(next);
        setSize(block, before + next->units, true);
    }
    if (block->units >= units) {
        used_ -= before * unit;
        trim(block, units);
        used_ += block->units * unit;
        return part;
    }
    void *const other = allocate(size);
    if (other) {
        __builtin_memcpy(other, part, (before * unit) - headSize);
        free(part);
    }
    return other;
}

} // namespace ol
