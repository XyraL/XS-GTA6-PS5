#include "ol/memory.hpp"

#include "core/host.hpp"

namespace ol::memory {

namespace {

constexpr uintptr_t lowest = 0x10000;
constexpr uintptr_t highest = 0x800000000000;

/* The game's code can be run but not read, so touching it crashes. */
bool overlapsCode(uintptr_t address, size_t size) {
    return address < addresses::codeEnd.get() && address + size > host()->imageBase;
}

} // namespace

bool isReadable(uintptr_t address, size_t size) {
    return address >= lowest && address < highest && size <= highest - address && !overlapsCode(address, size);
}

bool isMapped(uintptr_t address, size_t size, MemoryUse use) {
    constexpr uint32_t mayRead = 1;
    constexpr uint32_t mayWrite = 2;
    auto *const ask = host()->memoryRights;
    if (!ask || size == 0 || !isReadable(address, size)) {
        return false;
    }
    const uint32_t needed = use == MemoryUse::Write ? mayRead | mayWrite : mayRead;
    for (uintptr_t at = address; at < address + size;) {
        void *start = nullptr;
        void *end = nullptr;
        uint32_t rights = 0;
        if (ask(reinterpret_cast<const void *>(at), &start, &end, &rights) != 0 || (rights & needed) != needed) {
            return false;
        }
        const auto last = reinterpret_cast<uintptr_t>(end);
        const uintptr_t next = last + (last & 1U); /* should it be the last byte and not the one after it */
        if (next <= at) {
            return false;
        }
        at = next;
    }
    return true;
}

bool readBytes(uintptr_t address, void *out, size_t size) {
    if (!isReadable(address, size)) {
        __builtin_memset(out, 0, size);
        return false;
    }
    __builtin_memcpy(out, reinterpret_cast<const void *>(address), size);
    return true;
}

bool writeBytes(uintptr_t address, const void *data, size_t size) {
    if (!isReadable(address, size)) {
        return false;
    }
    __builtin_memcpy(reinterpret_cast<void *>(address), data, size);
    return true;
}

uintptr_t readPointer(uintptr_t address) {
    const auto value = read<uintptr_t>(address);
    return isReadable(value, 1) ? value : 0;
}

} // namespace ol::memory
