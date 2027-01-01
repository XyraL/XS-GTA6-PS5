#include "ol_loader/log.hpp"
#include "ol_loader/process.hpp"

#include <cstring>

/* The game is this program. */

using namespace ol::loader;

uint8_t *Process::findShared(uint64_t address, size_t /*size*/) const {
    return reinterpret_cast<uint8_t *>(address);
}

bool Process::readBytes(uint64_t address, std::span<uint8_t> out) const {
    std::memcpy(out.data(), reinterpret_cast<const void *>(address), out.size());
    return true;
}

uint64_t Process::readPointer(uint64_t address) const {
    return address == 0 ? 0 : read<uint64_t>(address).value_or(0);
}

bool Process::write(uint64_t address, Bytes bytes) const {
    std::memcpy(reinterpret_cast<void *>(address), bytes.data(), bytes.size());
    return true;
}

bool Process::writeVerified(uint64_t address, Bytes bytes) const {
    return write(address, bytes);
}

bool Process::patch(uint64_t address, Bytes bytes) const {
    return write(address, bytes);
}

void ol::loader::detail::logLine(const char * /*line*/) {}
