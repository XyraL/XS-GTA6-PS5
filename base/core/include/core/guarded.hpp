#pragma once

#include "ol/types.hpp"

namespace ol {

/*
 * A value that one side writes while the other one may read it, without either of them waiting. `turn` is odd while it
 * is written, and another one afterwards.
 */
template <typename T> struct Guarded {
    uint32_t turn;
    T value;

    void write(const T &next) {
        const uint32_t before = __atomic_load_n(&turn, __ATOMIC_RELAXED) & ~1U;
        __atomic_store_n(&turn, before + 1, __ATOMIC_SEQ_CST);
        __builtin_memcpy(&value, &next, sizeof value);
        __atomic_store_n(&turn, before + 2, __ATOMIC_RELEASE);
    }

    /* Returns false when it was just being written. What `out` has then makes no sense. */
    [[nodiscard]] bool read(T &out) const {
        const uint32_t before = __atomic_load_n(&turn, __ATOMIC_ACQUIRE);
        __builtin_memcpy(&out, &value, sizeof out);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        return (before & 1U) == 0 && __atomic_load_n(&turn, __ATOMIC_RELAXED) == before;
    }

    /* Another number after each change. */
    [[nodiscard]] uint32_t version() const { return __atomic_load_n(&turn, __ATOMIC_ACQUIRE); }
};

/* Values that go one way, each of them once and in order. */
template <typename T, uint32_t room> struct Lane {
    uint32_t written;
    uint32_t taken;
    T values[room];

    /* Returns false when it is full. */
    bool put(const T &value) {
        const uint32_t at = written;
        if (at - __atomic_load_n(&taken, __ATOMIC_ACQUIRE) >= room) {
            return false;
        }
        __builtin_memcpy(&values[at % room], &value, sizeof value);
        __atomic_store_n(&written, at + 1, __ATOMIC_RELEASE);
        return true;
    }

    /* Returns false when there is none. */
    bool take(T &out) {
        const uint32_t at = taken;
        if (__atomic_load_n(&written, __ATOMIC_ACQUIRE) == at) {
            return false;
        }
        __builtin_memcpy(&out, &values[at % room], sizeof out);
        __atomic_store_n(&taken, at + 1, __ATOMIC_RELEASE);
        return true;
    }
};

} // namespace ol
