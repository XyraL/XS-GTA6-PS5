#pragma once

#include "game.hpp"

#include <algorithm>
#include <sys/mman.h>
#include <vector>

/* Memory for mods that were made for the PC, and natives that they can call, as the loader gives them to the core. */
class FakeModRoom {
  public:
    static constexpr size_t size = 0x1000000;

    /* After test::start, and before anything asks for it. */
    static void use(std::vector<ol::GameNative> known = {}) {
        static void *const room =
            mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        static std::vector<ol::GameNative> natives;
        natives = std::move(known);
        std::sort(natives.begin(), natives.end(),
                  [](const ol::GameNative &a, const ol::GameNative &b) { return a.id < b.id; });
        ol::test::game.host.mods = {.bytes = static_cast<uint8_t *>(room),
                                    .size = size,
                                    .natives = natives.data(),
                                    .nativeCount = static_cast<int32_t>(natives.size()),
                                    .isPossible = true};
    }

    template <typename Function> static ol::GameNative native(uint64_t id, Function *function) {
        return {.id = id, .handler = reinterpret_cast<uint64_t>(function)};
    }
};
