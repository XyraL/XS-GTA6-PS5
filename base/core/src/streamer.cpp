#include "core/streamer.hpp"

#include "core/host.hpp"
#include "ol/hash.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/text.hpp"

namespace ol::streamer {

namespace {

constexpr uint32_t resourceMagic = 0x38435352; /* RSC8 */
constexpr uint32_t headSize = 16;              /* of a file, in front of its contents */
constexpr uint32_t systemMask = 0x7ffffff0;
constexpr uint32_t graphicsMask = 0xfffffff0;
constexpr uint32_t noEntry = 0xffff;

/* Places in the vtables of the game, and the values that were seen there. */
namespace slot {
constexpr uint32_t moduleFind = 0x18;
constexpr uint32_t read = 0x68;
constexpr uint32_t archiveReader = 0x78;
constexpr uint32_t order = 0x188;
constexpr uint32_t nameKey = 0x2a8;
constexpr uint32_t nameHash = 0x2b0;
constexpr uint32_t kind = 0x2b8;
constexpr uint32_t storedSize = 0x2d8;
constexpr uint32_t sizeWords = 0x310;
constexpr uint32_t openEntry = 0x320;
} // namespace slot

/* The list of files that are in no archive. */
constexpr uint32_t rowPages = 0x25a8;
constexpr uint32_t rowCount = 0x27a8;
constexpr uint32_t rowsOnPage = 1024;

struct Row {
    uint32_t magic;
    uint32_t flags;
    uint32_t system;
    uint32_t graphics;
    uint64_t size;
    int64_t changed;
    uintptr_t path;
    uint8_t kind; /* the game fills it in */
    uint8_t unknown[7];
};

static_assert(sizeof(Row) == 0x30, "the list of files must match the game");

/* A module knows all files of one kind by name. */
constexpr uint32_t moduleBase = 0x8;
constexpr uint32_t moduleVersion = 0x2c;
constexpr uint32_t moduleSize = 0x30;
constexpr uint32_t moduleIsWide = 0x15; /* in front of its vtable */

struct Key {
    uint32_t kind;
    uint32_t unknown;
    uint64_t name;
};

/* The manager has a bit for everything in memory, and what was asked for in many short lists of bits. */
constexpr uint32_t managerLoaded = 0x16850;
constexpr uint32_t managerLists = 503;
constexpr uint32_t managerListSize = 0xa0;
constexpr uint32_t managerListBits = 0x68;

struct KnownModule {
    FileKind kind;
    uint32_t version; /* 0 when it is not known */
};

constexpr KnownModule modules[] = {
    {.kind = FileKind::Drawable, .version = 177},
    {.kind = FileKind::Fragment, .version = 0x62},
    {.kind = FileKind::DrawableSet, .version = 0},
    {.kind = FileKind::TextureSet, .version = 3},
};

constexpr auto allNeeds =
    listOf<addresses::rawFiles, addresses::rawFilesAdd, addresses::rawFilesOrder, addresses::streamModules,
           addresses::streamManager, addresses::streamHandles, addresses::streamResources, addresses::streamCanDrop,
           addresses::streamDrop, addresses::fileDevice, addresses::diskRead, addresses::memoryBatchesBegun,
           addresses::memoryBatchesDone, addresses::archives, addresses::codeEnd>;

template <typename... Parts> void say(const Parts &...parts) {
    char line[200];
    TextWriter(line).append("models: ", parts...);
    log(line);
}

/* Whether the game can run what is there. */
bool isCode(uintptr_t address) {
    return address >= host()->imageBase && address < addresses::codeEnd.get();
}

/* A function of an object of the game, or nullptr. */
template <typename Function> Function *functionOf(uintptr_t object, uint32_t place) {
    const uintptr_t table = memory::readPointer(object);
    const auto address = table != 0 ? memory::read<uintptr_t>(table + place) : 0;
    return isCode(address) ? reinterpret_cast<Function *>(address) : nullptr;
}

uintptr_t rawFiles() {
    return memory::readPointer(addresses::rawFiles.get());
}

uintptr_t manager() {
    return memory::readPointer(addresses::streamManager.get());
}

uintptr_t moduleOf(FileKind kind) {
    return memory::readPointer(addresses::streamModules.get() + (static_cast<uint64_t>(kind) * sizeof(uintptr_t)));
}

bool hasBit(uintptr_t bits, uint32_t index) {
    return (memory::read<uint32_t>(bits + (uint64_t{index / 32} * sizeof(uint32_t))) >> (index % 32) & 1U) != 0;
}

uintptr_t rowOf(uint32_t handle) {
    const uintptr_t page =
        memory::readPointer(rawFiles() + rowPages + (uint64_t{handle / rowsOnPage} * sizeof(uintptr_t)));
    return page != 0 ? page + (uint64_t{handle % rowsOnPage} * sizeof(Row)) : 0;
}

bool fillRow(uint32_t handle, const char *path, const FileHead &head) {
    const uintptr_t row = rowOf(handle);
    if (!memory::isMapped(row, sizeof(Row), memory::MemoryUse::Write)) {
        return false;
    }
    /* The game counts as Windows does: from 1601, in steps of 100 nanoseconds. */
    constexpr int64_t secondsBefore1970 = 11'644'473'600;
    constexpr int64_t partsOfSecond = 10'000'000;
    Row filled = memory::read<Row>(row);
    filled.magic = resourceMagic;
    filled.flags = head.flags;
    filled.system = head.system;
    filled.graphics = head.graphics;
    filled.size = head.size;
    filled.changed = (head.changed + secondsBefore1970) * partsOfSecond;
    filled.path = reinterpret_cast<uintptr_t>(path);
    return memory::write<Row>(row, filled);
}

/* --- Objects with functions of ours ------------------------------------------------------------------- */

/* An object of the game can get another vtable: the same one, with a function of ours in one place. The game also keeps
 * something in front of them. */
class OwnTable {
  public:
    static constexpr uint32_t before = 0x20;
    static constexpr uint32_t size = 0x418;

    [[nodiscard]] uintptr_t address() const { return reinterpret_cast<uintptr_t>(bytes_) + before; }
    [[nodiscard]] bool isUsedBy(uintptr_t object) const { return memory::readPointer(object) == address(); }

    template <typename Function> bool give(uintptr_t object, uint32_t place, Function *function) {
        const uintptr_t table = memory::readPointer(object);
        if (table == 0 || !memory::isMapped(table - before, before + size) ||
            !memory::isMapped(object, sizeof(uintptr_t), memory::MemoryUse::Write) ||
            !memory::readBytes(table - before, bytes_, before + size)) {
            return false;
        }
        const auto own = reinterpret_cast<uintptr_t>(function);
        __builtin_memcpy(bytes_ + before + place, &own, sizeof own);
        stock_ = table;
        /* At once, as other threads use the object. */
        __atomic_store_n(reinterpret_cast<uintptr_t *>(object), address(), __ATOMIC_RELEASE);
        return true;
    }

    void takeBack(uintptr_t object) const {
        if (stock_ != 0 && isUsedBy(object)) {
            __atomic_store_n(reinterpret_cast<uintptr_t *>(object), stock_, __ATOMIC_RELEASE);
        }
    }

  private:
    alignas(16) uint8_t bytes_[before + size] = {};
    uintptr_t stock_ = 0;
};

OwnTable rawFilesTable;
OwnTable diskTable;

/* The game reads files with a lower number first. This is what it takes for files on the disk. */
uint32_t orderOfFiles() {
    constexpr uint32_t onDisk = 2;
    return onDisk;
}

using DiskRead = int64_t(uintptr_t disk, uintptr_t file, uint64_t offset, uint8_t *to, int32_t size);

/* About a millisecond, on one of the game's threads for loading. */
void waitABit() {
    constexpr uint64_t ticks = 1'500'000;
    const uint64_t start = __builtin_ia32_rdtsc();
    while (__builtin_ia32_rdtsc() - start < ticks) {
        __builtin_ia32_pause();
    }
}

/* The game asks the console for the memory of a file, and may start to read before it has it. Returns how often it
 * waited. */
int32_t waitForMemory() {
    constexpr int32_t mostWaits = 500;
    const auto read = [](const AddressId &id) {
        return __atomic_load_n(reinterpret_cast<const uint64_t *>(id.get()), __ATOMIC_ACQUIRE);
    };
    const uint64_t begun = read(addresses::memoryBatchesBegun);
    int32_t waits = 0;
    while (waits < mostWaits && read(addresses::memoryBatchesDone) < begun) {
        waitABit();
        waits++;
    }
    return waits;
}

/* Errors that go away when it is tried again. They come as a number below zero, or as the same 32 bits above it. */
bool isPassing(int64_t result) {
    constexpr uint32_t systemError = 0x80020000;
    constexpr uint32_t passing[] = {4, 5, 12, 14, 16, 35};
    const auto error = static_cast<uint32_t>(result);
    if ((result >= 0 && result <= INT32_MAX) || (error & 0xffff0000U) != systemError) {
        return false;
    }
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const uint32_t known : passing) {
        if ((error & 0xffffU) == known) {
            return true;
        }
    }
    return false;
}

/* How a read went, for the log. */
struct ReadNotes {
    int32_t waits = 0;
    int32_t failures = 0;
    uint32_t lastError = 0;
};

/* Until all of it is there, or the file ends. */
int64_t readAll(uintptr_t disk, uintptr_t file, uint64_t offset, uint8_t *to, int32_t size, ReadNotes &notes) {
    constexpr int64_t part = 0x4000;
    constexpr int32_t mostTries = 400;
    auto *const read = addresses::diskRead.function<DiskRead>();
    const auto isSome = [](int64_t result, int64_t most) { return result > 0 && result <= most; };
    const int64_t first = read(disk, file, offset, to, size);
    if (first == size || (!isSome(first, size) && !isPassing(first))) {
        return first;
    }
    int64_t done = isSome(first, size) ? first : 0;
    if (done == 0) {
        notes.failures++;
        notes.lastError = static_cast<uint32_t>(first);
    }
    for (int32_t tries = 0; done < size && tries < mostTries;) {
        const int64_t rest = size - done < part ? size - done : part;
        const int64_t more =
            read(disk, file, offset + static_cast<uint64_t>(done), to + done, static_cast<int32_t>(rest));
        if (isSome(more, rest)) {
            done += more;
            tries = 0;
            continue;
        }
        if (more != 0) {
            notes.failures++;
            notes.lastError = static_cast<uint32_t>(more);
        }
        if (!isPassing(more)) {
            break;
        }
        tries++;
        waitABit();
    }
    return done > 0 ? done : first;
}

/* The second address of a resource. */
uint64_t startOf(const uint8_t *contents) {
    uint64_t pointer = 0;
    __builtin_memcpy(&pointer, contents + sizeof pointer, sizeof pointer);
    return pointer;
}

bool startsLikeResource(const uint8_t *contents) {
    constexpr uint64_t systemPlace = 5; /* the first digit of an address in the first part */
    return startOf(contents) >> 28U == systemPlace;
}

/* In place of the game's own function, on its threads for loading. Other files come through here too, and get what they
 * always did. A model that did not arrive whole closes the game when it is used, so each one is in the log. */
int64_t readFromDisk(uintptr_t disk, uintptr_t file, uint64_t offset, uint8_t *to, int32_t size) {
    constexpr int32_t mostTries = 6;
    constexpr int32_t smallestModel = 0x1000;
    constexpr int32_t mostLogged = 150;
    static int32_t logged = 0;
    ReadNotes notes;
    if (offset != headSize || size < smallestModel) {
        return readAll(disk, file, offset, to, size, notes);
    }
    const bool isLogged = __atomic_fetch_add(&logged, 1, __ATOMIC_RELAXED) < mostLogged;
    if (isLogged) {
        say("the game reads ", size, " bytes to ", Hex{reinterpret_cast<uintptr_t>(to)});
    }
    notes.waits = waitForMemory();
    int64_t done = readAll(disk, file, offset, to, size, notes);
    int32_t again = 0;
    while (again < mostTries && done == size && !startsLikeResource(to)) {
        notes.waits += waitForMemory();
        waitABit();
        again++;
        done = readAll(disk, file, offset, to, size, notes);
    }
    if (isLogged) {
        char line[200];
        TextWriter text(line);
        text.append("the game has ", done, " of ", size, " bytes");
        if (done == size) {
            text.append(", they start with ", Hex{startOf(to)});
        }
        text.append("; waits ", notes.waits, ", again ", again, ", failures ", notes.failures);
        if (notes.failures > 0) {
            text.append(" (", Hex{notes.lastError}, ")");
        }
        say(line);
    }
    return done;
}

} // namespace

/* --- Looking ------------------------------------------------------------------------------------------- */

const char *look() {
    constexpr const char *elsewhere = "The game keeps its files in another way than expected";
    if (!areKnown(needs<allNeeds>)) {
        return "This version of the game is not known well enough for it";
    }
    const uintptr_t files = rawFiles();
    const uintptr_t table = memory::readPointer(files);
    if (!memory::isMapped(files, rowCount + sizeof(uint32_t)) ||
        !memory::isMapped(table - OwnTable::before, OwnTable::before + OwnTable::size)) {
        say("the list of files is not at ", Hex{files});
        return elsewhere;
    }
    const auto order = memory::read<uintptr_t>(table + slot::order);
    const auto used = memory::read<uint32_t>(files + rowCount);
    say("list of files at ", Hex{files}, ", ", used, " in it, order ", Hex{order});
    if (used >= noEntry) {
        return elsewhere;
    }
    if (!rawFilesTable.isUsedBy(files) && order != addresses::rawFilesOrder.get()) {
        return "Another mod loader already uses the game's files";
    }
    char line[200]; /* one for all of them, as the log only takes a few lines at a time */
    TextWriter kinds(line);
    bool isVersionRight = true;
    for (const KnownModule &known : modules) {
        const uintptr_t module = moduleOf(known.kind);
        if (!memory::isMapped(module, moduleSize)) {
            say("kind ", static_cast<int32_t>(known.kind), " is not at ", Hex{module});
            return elsewhere;
        }
        const auto version = memory::read<uint32_t>(module + moduleVersion);
        kinds.append(", kind ", static_cast<int32_t>(known.kind), " has version ", version, " from ");
        kinds.append(memory::read<uint32_t>(module + moduleBase));
        isVersionRight = isVersionRight && (known.version == 0 || known.version == version);
    }
    say(line + 2);
    if (!isVersionRight) {
        return "The game reads another version of these files";
    }
    const uintptr_t streams = manager();
    const uintptr_t handles = memory::readPointer(addresses::streamHandles.get());
    const uintptr_t resources = memory::readPointer(addresses::streamResources.get());
    const uintptr_t archives = memory::readPointer(addresses::archives.get());
    const bool isThere = memory::isMapped(streams, managerLoaded + sizeof(uintptr_t)) &&
                         memory::isMapped(memory::readPointer(streams + managerLoaded), sizeof(uint32_t)) &&
                         memory::isMapped(handles, sizeof(uint32_t)) && memory::isMapped(resources, sizeof(uint32_t)) &&
                         memory::isMapped(archives, 0x28);
    say("manager ", Hex{streams}, ", handles ", Hex{handles}, ", resources ", Hex{resources}, ", archives ",
        memory::read<uint16_t>(archives));
    return isThere ? nullptr : elsewhere;
}

FileName fileNameOf(const char *name) {
    constexpr size_t digits = 16;
    if (name[0] == '0' && name[1] == 'x' && textLength(name) == digits + 2) {
        uint64_t hash = 0;
        bool isHash = true;
        for (size_t i = 2; i < digits + 2; i++) {
            const char letter = name[i];
            const bool isDigit = letter >= '0' && letter <= '9';
            isHash = isHash && (isDigit || (letter >= 'a' && letter <= 'f'));
            hash = (hash << 4U) | static_cast<uint64_t>(isDigit ? letter - '0' : letter - 'a' + 10);
        }
        if (isHash) {
            return {.hash = hash};
        }
    }
    return {.hash = hashOf(name), .key = textKeyOf(name)};
}

uint32_t findFile(FileKind kind, const FileName &name) {
    constexpr uint32_t shortKey = 3;
    constexpr uint32_t unknownName = 0x3fffff;
    constexpr uint32_t indexMask = 0x0fffffff;
    const uintptr_t module = moduleOf(kind);
    auto *const find = functionOf<uint32_t(uintptr_t module, const Key *key)>(module, slot::moduleFind);
    if (!find) {
        return none;
    }
    const uint32_t isWide = memory::read<uint8_t>(memory::readPointer(module) - moduleIsWide) & 1U;
    if (isWide == 0 && name.key == 0) {
        return none;
    }
    const Key key = {.kind = shortKey + isWide, .unknown = 0, .name = isWide != 0 ? name.hash : name.key};
    const uint32_t local = find(module, &key) & unknownName;
    return local == unknownName ? none : (local + memory::read<uint32_t>(module + moduleBase)) & indexMask;
}

bool isUsable(uint32_t index) {
    const uintptr_t resources = memory::readPointer(addresses::streamResources.get());
    return memory::isMapped(resources + (uint64_t{index / 32} * sizeof(uint32_t)), sizeof(uint32_t)) &&
           hasBit(resources, index) && (handleOf(index) & noEntry) != noEntry;
}

/* Without an answer it counts as loaded, so that it stays as it is. */
bool isLoaded(uint32_t index) {
    const uintptr_t bits = memory::readPointer(manager() + managerLoaded);
    return bits == 0 || hasBit(bits, index);
}

bool isAskedFor(uint32_t index) {
    const uintptr_t bits =
        memory::readPointer(manager() + (uint64_t{index % managerLists} * managerListSize) + managerListBits);
    return bits != 0 && hasBit(bits, index / managerLists);
}

bool canDrop(uint32_t index) {
    constexpr uint32_t answer = 0xff;
    return (addresses::streamCanDrop.function<uint32_t(uint32_t index)>()(index) & answer) != 0;
}

void drop(uint32_t index) {
    addresses::streamDrop.function<void(uintptr_t manager, uint32_t index, uint32_t unknown)>()(manager(), index, 0);
}

/* --- Changes ------------------------------------------------------------------------------------------- */

uint32_t handleOf(uint32_t index) {
    const uintptr_t place = memory::readPointer(addresses::streamHandles.get()) + (uint64_t{index} * sizeof(uint32_t));
    return memory::isMapped(place, sizeof(uint32_t)) ? memory::read<uint32_t>(place) : none;
}

void setHandle(uint32_t index, uint32_t handle) {
    const uintptr_t place = memory::readPointer(addresses::streamHandles.get()) + (uint64_t{index} * sizeof(uint32_t));
    if (memory::isMapped(place, sizeof(uint32_t), memory::MemoryUse::Write)) {
        __atomic_store_n(reinterpret_cast<uint32_t *>(place), handle, __ATOMIC_RELEASE);
    }
}

const char *replaceReading(const char *path) {
    constexpr const char *failed = "The game did not let go of its files";
    const uintptr_t files = rawFiles();
    auto *const deviceOf = addresses::fileDevice.function<uintptr_t(const char *path, int32_t readOnly)>();
    const uintptr_t disk = deviceOf(path, 1);
    if (!memory::isMapped(disk, sizeof(uintptr_t))) {
        say("nothing reads ", path);
        return "The game can not read from the disk";
    }
    /* Both have to be as expected before the first one changes. */
    const bool isDiskOurs = diskTable.isUsedBy(disk);
    const bool areFilesOurs = rawFilesTable.isUsedBy(files);
    const auto read = memory::read<uintptr_t>(memory::readPointer(disk) + slot::read);
    const auto order = memory::read<uintptr_t>(memory::readPointer(files) + slot::order);
    say("the disk is at ", Hex{disk}, ", reads with ", Hex{read}, ", order ", Hex{order});
    if ((!isDiskOurs && read != addresses::diskRead.get()) ||
        (!areFilesOurs && order != addresses::rawFilesOrder.get())) {
        return "Another mod loader already reads the game's files";
    }
    if (!isDiskOurs && !diskTable.give(disk, slot::read, readFromDisk)) {
        return failed;
    }
    if (!areFilesOurs && !rawFilesTable.give(files, slot::order, orderOfFiles)) {
        if (!isDiskOurs) {
            diskTable.takeBack(disk);
        }
        return failed;
    }
    return nullptr;
}

uint32_t addFile(const char *path, const FileHead &head) {
    constexpr int32_t addIt = 1;
    constexpr uint32_t unknownKind = 0xff;
    const uintptr_t files = rawFiles();
    auto *const add =
        addresses::rawFilesAdd.function<uint32_t(uintptr_t files, const char *path, int32_t add, uint32_t kind)>();
    const uint32_t handle = add(files, path, addIt, unknownKind) & noEntry;
    const auto used = memory::read<uint32_t>(files + rowCount);
    if (handle == noEntry || handle >= used) {
        say("no place for ", path, ": ", handle, " of ", used);
        return none;
    }
    return fillRow(handle, path, head) ? handle : none;
}

bool changeFile(uint32_t handle, const char *path, const FileHead &head) {
    return fillRow(handle, path, head);
}

const char *findPlace(uint32_t handle, FileKind kind, const FileName &name, uint32_t &index) {
    constexpr uint32_t anyKind = 0xff;
    const uintptr_t files = rawFiles();
    auto *const kindOf = functionOf<uint32_t(uintptr_t files, uint32_t handle)>(files, slot::kind);
    auto *const hashOfFile = functionOf<uint64_t(uintptr_t files, uint32_t handle)>(files, slot::nameHash);
    auto *const keyOfFile = functionOf<uint32_t(uintptr_t files, uint32_t handle)>(files, slot::nameKey);
    if (!kindOf || !hashOfFile || !keyOfFile) {
        return "The game keeps its files in another way than expected";
    }
    const uint32_t itsKind = kindOf(files, handle) & anyKind;
    if (itsKind != static_cast<uint32_t>(kind)) {
        say("file ", handle, " has kind ", itsKind);
        return "The game takes the file for another kind";
    }
    /* Both ways to the name have to agree, unless the file has the hash for a name. */
    if (name.key != 0 && (hashOfFile(files, handle) != name.hash || keyOfFile(files, handle) != name.key)) {
        say("file ", handle, " is called ", Hex{hashOfFile(files, handle)}, ", not ", Hex{name.hash});
        return "The game reads the name of the file in another way";
    }
    const auto row = memory::read<Row>(rowOf(handle));
    const uint32_t version = (row.system & 0xfU) << 4U | (row.graphics & 0xfU);
    const auto expected = memory::read<uint32_t>(moduleOf(kind) + moduleVersion);
    if (expected != version) {
        say("file ", handle, " has version ", version, ", not ", expected);
        return "The file is for another version of the game";
    }
    index = findFile(kind, name);
    if (index == none) {
        return "The game has nothing with this name";
    }
    if (!isUsable(index)) {
        say("place ", index, " has handle ", Hex{handleOf(index)});
        return "The game has nothing in this place";
    }
    return nullptr;
}

/* --- Files of the game --------------------------------------------------------------------------------- */

const char *StockFile::open(uint32_t handle) {
    constexpr uint32_t listStart = 0x10;
    constexpr uint32_t otherListStart = 0x20;
    constexpr uint32_t inFirstList = 1000;
    constexpr const char *failed = "The game's archive can not be read";
    const uint32_t archive = handle >> 16U;
    if (archive == 0) {
        return "This is not a file of the game at the moment";
    }
    const uintptr_t all = memory::readPointer(addresses::archives.get());
    const bool isFirst = archive < inFirstList;
    const uintptr_t list = memory::readPointer(all + (isFirst ? listStart : otherListStart));
    const uintptr_t place = list + (uint64_t{isFirst ? archive : archive - inFirstList} * sizeof(uintptr_t));
    const uintptr_t object = memory::isMapped(place, sizeof(uintptr_t)) ? memory::readPointer(place) : 0;
    auto *const readerOf = functionOf<uintptr_t(uintptr_t object)>(object, slot::archiveReader);
    say("archive ", archive, " at ", Hex{object});
    if (!readerOf) {
        return failed;
    }
    reader_ = readerOf(object);
    auto *const sizeOf = functionOf<uint32_t(uintptr_t reader, uint32_t handle)>(reader_, slot::storedSize);
    auto *const wordsOf = functionOf<uint64_t(uintptr_t reader, uint32_t handle)>(reader_, slot::sizeWords);
    auto *const openIt =
        functionOf<uintptr_t(uintptr_t reader, uint32_t handle, uint64_t * start)>(reader_, slot::openEntry);
    if (!sizeOf || !wordsOf || !openIt || !functionOf<DiskRead>(reader_, slot::read)) {
        return failed;
    }
    const uint32_t stored = sizeOf(reader_, handle);
    const uint64_t words = wordsOf(reader_, handle);
    system_ = static_cast<uint32_t>(words);
    graphics_ = static_cast<uint32_t>(words >> 32U);
    say("file ", Hex{handle}, ": ", stored, " bytes there, sizes ", Hex{system_}, " and ", Hex{graphics_});
    if (size() == 0 || stored < size()) {
        return "The game keeps this file packed";
    }
    start_ = 0;
    file_ = openIt(reader_, handle, &start_);
    if (file_ == 0 || file_ == UINT64_MAX) {
        return failed;
    }
    /* Its own 16 bytes may be in front. */
    uint8_t first[headSize * 2] = {};
    if (!read(0, first, sizeof first)) {
        return failed;
    }
    const bool hasFront = startsLikeResource(first + headSize) && stored >= size() + headSize;
    if (!hasFront && !startsLikeResource(first)) {
        return "The game keeps this file packed";
    }
    start_ += hasFront ? headSize : 0;
    return nullptr;
}

uint64_t StockFile::size() const {
    return uint64_t{system_ & systemMask} + (graphics_ & graphicsMask);
}

bool StockFile::read(uint64_t at, uint8_t *to, uint32_t size) const {
    constexpr int32_t mostTries = 50;
    auto *const readIt = functionOf<DiskRead>(reader_, slot::read);
    uint32_t done = 0;
    for (int32_t i = 0; i < mostTries && done < size && readIt; i++) {
        const int64_t more = readIt(reader_, file_, start_ + at + done, to + done, static_cast<int32_t>(size - done));
        if (more <= 0 && !isPassing(more)) {
            return false;
        }
        if (more <= 0) {
            waitABit();
        } else {
            done += static_cast<uint32_t>(more);
        }
    }
    return done == size;
}

bool StockFile::readName(List<char> out) const {
    constexpr uint64_t namePlace = 0xc0;
    constexpr uint64_t systemStart = 0x50000000;
    uint64_t pointer = 0;
    out[0] = '\0';
    if (!read(namePlace, reinterpret_cast<uint8_t *>(&pointer), sizeof pointer) || pointer < systemStart ||
        pointer - systemStart + static_cast<uint64_t>(out.size()) > (system_ & systemMask) ||
        !read(pointer - systemStart, reinterpret_cast<uint8_t *>(out.begin()), static_cast<uint32_t>(out.size()))) {
        return false;
    }
    for (char &letter : out) {
        if (letter == '.' || letter == '\0') {
            letter = '\0';
            return out[0] != '\0';
        }
    }
    out[0] = '\0';
    return false;
}

} // namespace ol::streamer
