#pragma once

#include "core/lua_libc.hpp"
#include "ol/pc_mod.hpp"

/* What the parts that run mods for the PC share. */

namespace ol::pc {

/* --- The file of a mod (pc_image.cpp) --------------------------------------------------------------- */

/* A part of the file that is found through the table at its start. */
struct __attribute__((packed)) Directory {
    uint32_t place;
    uint32_t size;
};

enum class DirectoryId : uint8_t { Exports = 0, Imports = 1, Relocations = 5, Tls = 9, DotNet = 14 };

struct Image {
    uint8_t *bytes = nullptr; /* where it runs */
    uint32_t size = 0;
    uint32_t entry = 0;    /* 0 for none */
    uint32_t sections = 0; /* where their table is */
    uint32_t sectionCount = 0;
    Directory directories[16] = {};

    [[nodiscard]] const Directory &directory(DirectoryId id) const { return directories[static_cast<uint8_t>(id)]; }

    /* A place in it, or nullptr when `length` bytes there are not all inside. */
    [[nodiscard]] uint8_t *at(uint64_t place, uint64_t length) const {
        return place <= size && length <= size - place ? bytes + place : nullptr;
    }
    template <typename T> [[nodiscard]] T *at(uint64_t place) const {
        return reinterpret_cast<T *>(at(place, sizeof(T)));
    }

    /* A text in it, or "". */
    [[nodiscard]] const char *text(uint64_t place) const;

    [[nodiscard]] const void *exported(const char *name) const;
};

/* What Windows would tell a program about its thread. The code of a mod reads it at fixed places. */
struct ThreadBlock {
    uint64_t unknown1;
    uint64_t stackStart; /* the high end */
    uint64_t stackEnd;
    uint64_t unknown2[3];
    ThreadBlock *self;
    uint64_t unknown3;
    uint64_t processId;
    uint64_t threadId;
    uint64_t unknown4;
    void **tls;
    uint8_t *process;
    uint32_t lastError;
    uint32_t unknown5;
    uint8_t rest[0x1790];
};
static_assert(offsetof(ThreadBlock, self) == 0x30, "it must be as in Windows");
static_assert(offsetof(ThreadBlock, threadId) == 0x48, "it must be as in Windows");
static_assert(offsetof(ThreadBlock, tls) == 0x58, "it must be as in Windows");
static_assert(offsetof(ThreadBlock, lastError) == 0x68, "it must be as in Windows");
static_assert(sizeof(ThreadBlock) == 0x1800, "it must be as in Windows");

/* How much memory it needs to run. 0 and a problem when it is not a mod for this. */
uint32_t sizeOfImage(List<const uint8_t> file, const char *&problem);

/* Puts the file where it runs. The memory is empty, and has the size from above. These return what is wrong, or
 * nullptr. */
const char *mapImage(List<const uint8_t> file, uint8_t *memory, Image &image);

/* Fills in the addresses of the functions that it needs from others. `find` returns nullptr when it cannot be used
 * without this one, and says why. */
using FindFunction = const void *(*)(const char *library, const char *name, void *data);
const char *connectImage(const Image &image, FindFunction find, void *data);

/* The code finds its thread through a register that belongs to the game here. Leads it to the block instead. Returns
 * how many places there were. */
int32_t moveThreadReads(const Image &image, const ThreadBlock &block);

/* --- Mods and their threads (pc_mod.cpp) -------------------------------------------------------------- */

struct Mod;

struct Thread {
    bool isUsed = false;
    bool isStarted = false;
    bool isDone = false;
    int32_t mod = noPcMod;
    PcMain *main = nullptr;
    void *data = nullptr;
    uint8_t *stack = nullptr;
    int64_t wakeAt = 0;
    uint32_t id = 0;
    uint32_t result = 0;
    libc::JumpPlace place = {};
};

/* Text with [sections] and key=value lines. */
struct Settings {
    char *text = nullptr;
    size_t size = 0;
    bool isChanged = false;
};

struct Mod {
    static constexpr int32_t mostJobs = 32;
    static constexpr int32_t mostTls = 128;

    bool isUsed = false;
    char file[64] = {};
    char problem[160] = {};
    Image image;
    ThreadBlock *block = nullptr;
    void *parts = nullptr; /* all of its memory, in a list */
    PcJob jobs[mostJobs] = {};
    int32_t jobCount = 0;
    uint64_t tls[mostTls] = {};
    bool isTlsUsed[mostTls] = {};
    Settings settings;
};

Mod *findMod(int32_t mod);
Mod &callingMod();
Thread &callingThread();
Thread *findThread(uint32_t id);
int64_t now();

/* Waits for something that happens in another thread, for at most so many milliseconds. */
inline constexpr uint32_t forever = 0xffffffff;
template <typename IsReady> bool waitUntil(const IsReady &isReady, uint32_t patience = forever) {
    const int64_t start = now();
    while (!isReady()) {
        if (patience != forever && now() - start >= int64_t{patience}) {
            return false;
        }
        waitInPcMod(0);
    }
    return true;
}

/* The end of the calling thread. */
[[noreturn]] void leaveThread(uint32_t result);

/* Memory of the calling mod, which goes with it. */
void *allocate(size_t size);
void *allocateEmpty(size_t size);
void *resize(void *memory, size_t size);
void release(void *memory);
size_t sizeOf(const void *memory);
/* These have to be released with releaseAligned(). */
void *allocateAligned(size_t size, size_t alignment);
void releaseAligned(void *memory);

/* A function by its name, from the hook, from Windows or from another mod that runs. */
const void *findFunction(const char *library, const char *name);

/* Whether it is a library of Windows or the hook. */
enum class Library : uint8_t { Hook, Windows, Refused, Other };
Library kindOfLibrary(const char *name);
/* Without what comes before the name of the file, and for any kind of letters. */
bool isSameFile(const char *path, const char *name);

/* What a mod gets from us to give back later. Windows calls it a handle. */
struct Object {
    enum class Kind : uint32_t { None, Thread, Event, Mutex, Semaphore, File };

    static constexpr uint32_t expectedMagic = 0x4f4c504d;

    uint32_t magic = expectedMagic;
    Kind kind = Kind::None;
    uint32_t thread = 0; /* its id, or that of the one that has the mutex */
    int32_t count = 0;   /* of a semaphore, or how often the mutex was taken */
    int32_t most = 0;
    bool isSet = false; /* an event */
    bool staysSet = false;
    void *file = nullptr;
};

/* The object for a handle, or nullptr when it is not one of ours. */
Object *objectOf(void *handle);
Object *makeObject(Object::Kind kind);

/* Takes part in every call: the last problem, as Windows counts them. */
void setLastError(uint32_t error);

/* In the tables of functions. */
#define OL_PC_ENTRY(name, function)                                                                                    \
    { name, reinterpret_cast<const void *>(function) }

/* --- Functions for mods -------------------------------------------------------------------------------- */

List<const PcFunction> windowsFunctions(); /* pc_windows.cpp */
List<const PcFunction> threadFunctions();  /* pc_threads.cpp */
List<const PcFunction> fileFunctions();    /* pc_files.cpp */
List<const PcFunction> cFunctions();       /* pc_c.cpp */
List<const PcFunction> mathFunctions();    /* pc_math.cpp */

/* Nothing here tells what day it is, so the clock starts at a day of the past. In seconds since 1970. */
int64_t timeNow();

struct Date {
    int32_t year;
    int32_t month; /* from 1 */
    int32_t day;
    int32_t hour;
    int32_t minute;
    int32_t second;
    int32_t dayOfWeek; /* from Sunday */
    int32_t dayOfYear; /* from 0 */
};
Date dateOf(int64_t time);

/* A line in the log, with the name of the calling mod. */
void logForMod(const char *text);

/* A file next to the mods, which takes some frames. Files that are not there and those that nobody may write do not
 * open. What they are can be seen with isFile(). */
struct File;
File *openFile(const char *path, bool canWrite, bool isNew, bool isAtEnd);
size_t readFrom(File &file, void *out, size_t size);
size_t writeTo(File &file, const void *bytes, size_t size);
bool isAtEnd(const File &file);
int64_t moveIn(File &file, int64_t distance, int32_t from); /* 0: the start, 1: where it is, 2: the end */
int64_t sizeOfFile(const File &file);
void closeFile(File *file); /* saves it */

/* The settings next to the calling mod, before it starts. */
void loadSettings();
/* Those that have changed, from time to time. */
void saveSettings(Mod &mod);

/* --- Text (pc_text.cpp) --------------------------------------------------------------------------------- */

using Wide = char16_t;

size_t wideLength(const Wide *text);
/* Between UTF-8 and UTF-16, as many characters as there is room for. They return how many there would be, and put no
 * zero at the end. `length` is of the text. */
size_t toWide(const char *text, size_t length, Wide *out, size_t room);
size_t toNarrow(const Wide *text, size_t length, char *out, size_t room);

/* A wide text as a short one that ends with a zero. */
template <size_t size> void copyNarrow(char (&out)[size], const Wide *text) {
    const size_t length = text ? toNarrow(text, wideLength(text), out, size - 1) : 0;
    out[length < size ? length : size - 1] = '\0';
}

/* Like vsnprintf of Windows: `arguments` are 8 bytes each. Returns the whole length. In a wide format, %s is a wide
 * text. */
int32_t formatText(char *out, size_t size, const char *format, const uint64_t *arguments, bool isWide = false);

int compareLetters(const char *a, const char *b, size_t size); /* small and large letters are the same */

} // namespace ol::pc
