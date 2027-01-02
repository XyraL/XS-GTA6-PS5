#include "core/held.hpp"

#include "core/atomic.hpp"
#include "core/host.hpp"
#include "core/play.hpp"

namespace ol {

namespace {

constexpr int32_t most = 32;

/* Written in one go, so that no thread sees the place of one and the value of another. */
struct Held {
    uint32_t place = 0; /* from the start of the game, or 0 for none */
    float value = 0.0F;
};
static_assert(sizeof(Held) == sizeof(uint64_t));

Held next[most];
int32_t nextCount;
Atomic<Held> held[most];
Atomic<int32_t> heldCount;

} // namespace

bool memory::hold(uintptr_t address, float value) {
    const uintptr_t place = address - host()->imageBase;
    if (nextCount == most || place == 0 || place > UINT32_MAX || !isReadable(address, sizeof value)) {
        return false;
    }
    next[nextCount++] = {.place = static_cast<uint32_t>(place), .value = value};
    return writeBytes(address, &value, sizeof value);
}

void resetHeld() {
    heldCount.store(0);
    nextCount = 0;
}

void publishHeld() {
    for (int32_t i = 0; i < nextCount; i++) {
        held[i].store(next[i]);
    }
    heldCount.store(nextCount);
    nextCount = 0;
}

void writeHeld() {
    const int32_t size = heldCount.load();
    if (size == 0 || isGamePaused()) { /* without frames, nobody asks for it */
        return;
    }
    const uintptr_t base = host()->imageBase;
    for (int32_t i = 0; i < size; i++) {
        Held one = held[i].load();
        auto *const number = reinterpret_cast<float *>(base + one.place);
        __atomic_store(number, &one.value, __ATOMIC_RELAXED);
    }
}

} // namespace ol
