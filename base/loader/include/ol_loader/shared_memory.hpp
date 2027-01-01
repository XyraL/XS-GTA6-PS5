#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "ol_loader/stub.hpp"
#include "ol_version.hpp"

namespace ol::loader {

/* Two menus can load at the same time, so each has a name of its own. */
constexpr SharedMemoryName sharedMemoryNameOf(const char *menu) {
    constexpr uint32_t letters = 26;
    constexpr uint32_t prime = 16777619;
    uint32_t number = 2166136261U;
    for (; *menu != '\0'; menu++) {
        number = (number ^ static_cast<uint8_t>(*menu)) * prime;
    }
    SharedMemoryName name = {"/ol"};
    for (size_t i = 3; i < sizeof name.text - 1; i++, number /= letters) {
        name.text[i] = static_cast<char>('a' + (number % letters));
    }
    return name;
}

/*
 * Memory of the loader that the game can open too. The console counts it as the loader's, so it does not use up the
 * few megabytes that the game leaves free. It is empty at first, and stays for as long as one of the two has it.
 */
class SharedMemory {
  public:
    static constexpr SharedMemoryName name = sharedMemoryNameOf(version::menuId);

    static std::optional<SharedMemory> create(size_t size);

    SharedMemory(SharedMemory &&other) noexcept : bytes_(std::exchange(other.bytes_, {})) {}
    SharedMemory(const SharedMemory &) = delete;
    SharedMemory &operator=(const SharedMemory &) = delete;
    SharedMemory &operator=(SharedMemory &&) = delete;
    ~SharedMemory();

    [[nodiscard]] std::span<uint8_t> bytes() const { return bytes_; }

    /* Nobody else can open it from now on. */
    static void removeName();

    /* The number at its start. The game may change it at any time. */
    [[nodiscard]] uint64_t firstNumber() const;

  private:
    explicit SharedMemory(std::span<uint8_t> bytes) : bytes_(bytes) {}

    std::span<uint8_t> bytes_;
};

} // namespace ol::loader
