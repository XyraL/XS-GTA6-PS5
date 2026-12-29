#include "teleport/collectibles.hpp"

/* How the game keeps its finds is from OpenLeonidaModified (MIT, 2026 VI Emotes Contributors). */

using namespace ol;

namespace {

/* The game's hash table: a record is in the bucket of its number modulo the number of buckets. */
struct Table {
    uintptr_t buckets = 0;
    uint32_t count = 0;
};

struct Node {
    uint32_t record;
    uint32_t unknown;
    uintptr_t state;
    uintptr_t next;
};

static_assert(sizeof(Node) == 0x18, "finds must match the game");

constexpr uintptr_t statusAt = 0x20; /* in the state */
constexpr uint8_t foundBit = 1;

/* An empty one while no save is loaded. */
Table readTable() {
    constexpr uintptr_t bucketsAt = 0x48;
    constexpr uintptr_t countAt = 0x50;
    constexpr uint32_t mostBuckets = 0x10000;
    if (!areKnown(needs<findNeeds>)) {
        return {};
    }
    const uintptr_t manager = memory::readPointer(menu::addresses::discoverables.get());
    const uintptr_t buckets = manager != 0 ? memory::readPointer(manager + bucketsAt) : 0;
    const uint32_t count = buckets != 0 ? memory::read<uint32_t>(manager + countAt) : 0;
    return count <= mostBuckets ? Table{.buckets = buckets, .count = count} : Table{};
}

/* What the game keeps about it, or 0. */
uintptr_t stateOf(uint32_t record) {
    constexpr int32_t mostInBucket = 64;
    const Table table = readTable();
    if (table.count == 0 || record == 0) {
        return 0;
    }
    uintptr_t at = memory::readPointer(table.buckets + ((record % table.count) * sizeof(uintptr_t)));
    for (int32_t i = 0; at != 0 && i < mostInBucket; i++) {
        const auto node = memory::read<Node>(at);
        if (node.record == record) {
            return memory::isReadable(node.state, statusAt + 1) ? node.state : 0;
        }
        at = memory::isReadable(node.next, sizeof(Node)) ? node.next : 0;
    }
    return 0;
}

bool hasFoundBit(uintptr_t state) {
    return (memory::read<uint8_t>(state + statusAt) & foundBit) != 0;
}

} // namespace

namespace finds {

bool exists(uint32_t record) {
    return stateOf(record) != 0;
}

bool isFound(uint32_t record) {
    const uintptr_t state = stateOf(record);
    return state != 0 && hasFoundBit(state);
}

Mark mark(uint32_t record) {
    using MarkFound = void(uintptr_t state, uint32_t amount, uint32_t showsMessage);
    constexpr uintptr_t markAt = 16 * sizeof(uintptr_t); /* in the functions of its class */
    const uintptr_t state = stateOf(record);
    if (state == 0 || hasFoundBit(state)) {
        return Mark::Already;
    }
    /* Only a function that is known to be the right one is called. */
    const uintptr_t functions = memory::readPointer(state);
    const auto found = functions != 0 ? memory::read<uintptr_t>(functions + markAt) : 0;
    const bool isKnown = found == menu::addresses::findMark.get() || found == menu::addresses::findMarkCounted.get();
    if (!areKnown(needs<findMarkNeeds>) || found == 0 || !isKnown) {
        return Mark::Refused;
    }
    reinterpret_cast<MarkFound *>(found)(state, 1, 0);
    return hasFoundBit(state) ? Mark::Done : Mark::Refused;
}

} // namespace finds
