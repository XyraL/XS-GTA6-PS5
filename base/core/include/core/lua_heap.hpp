#pragma once

#include "ol/types.hpp"

namespace ol {

/*
 * Gives out parts of a block of memory, as malloc does. A part has 8 bytes in front of it, with its own size and the
 * size of the part before it, so parts that are free next to each other become one again. The free ones are in lists by
 * their size, and finding one that is large enough takes the same time whatever there is.
 */
class LuaHeap {
  public:
    /* The memory has to be aligned to 16 bytes. */
    void reset(void *memory, size_t size);

    /* nullptr when there is no room. */
    void *allocate(size_t size);
    void free(void *part);

    /* Moves it when it has to. Making one smaller always works. */
    void *resize(void *part, size_t size);

    /* Of the whole block, with what the parts need for themselves. */
    [[nodiscard]] size_t used() const { return used_; }

  private:
    static constexpr size_t unit = 16;
    static constexpr int32_t binCount = 192;
    static constexpr int32_t bitsPerWord = 64;

    struct Block;

    [[nodiscard]] Block *at(uint32_t place) const;
    [[nodiscard]] uint32_t placeOf(const Block *block) const;
    [[nodiscard]] Block *after(const Block *block) const;
    void setSize(Block *block, uint32_t units, bool isUsed);
    void link(Block *block);
    void unlink(Block *block);
    Block *find(uint32_t units);
    /* Keeps so many units of a part, and frees the rest. */
    void trim(Block *block, uint32_t units);
    void release(Block *block);

    uint8_t *memory_ = nullptr;
    uint32_t units_ = 0;
    size_t used_ = 0;
    uint32_t bins_[binCount] = {};
    uint64_t filled_[binCount / bitsPerWord] = {};
};

} // namespace ol
