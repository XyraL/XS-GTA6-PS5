#include "core/shared.hpp"

namespace ol {

/* The loader reads the block at any moment, so each counter changes only after what it counts. */

/* The game's threads for loading write here too. A line is not worth holding one of them up for long. */
void SharedBlock::log(const char *message) {
    constexpr int32_t mostRounds = 100'000;
    static bool isTaken = false;
    if (magic != expectedMagic) {
        return;
    }
    for (int32_t i = 0; __atomic_test_and_set(&isTaken, __ATOMIC_ACQUIRE); i++) {
        if (i == mostRounds) {
            return;
        }
        __builtin_ia32_pause();
    }
    const uint32_t line = logTail;
    TextWriter(logLines[line % logLineCount]).append(message);
    __atomic_store_n(&logTail, line + 1, __ATOMIC_RELEASE);
    __atomic_clear(&isTaken, __ATOMIC_RELEASE);
}

void SharedBlock::saveSettings(size_t (*write)(TextWriter &out)) {
    if (magic != expectedMagic) {
        return;
    }
    const uint32_t sequence = settingsSequence;
    __atomic_store_n(&settingsSequence, sequence + 1, __ATOMIC_SEQ_CST);
    TextWriter writer(settings);
    settingsLength = static_cast<uint32_t>(write(writer));
    __atomic_store_n(&settingsSequence, sequence + 2, __ATOMIC_RELEASE);
}

} // namespace ol
