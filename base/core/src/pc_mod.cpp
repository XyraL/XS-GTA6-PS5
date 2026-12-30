#include "core/host.hpp"
#include "core/lua_heap.hpp"
#include "core/pc_mods.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"

#if __has_feature(address_sanitizer)
extern "C" void __asan_unpoison_memory_region(const volatile void *memory, size_t size);
#endif

namespace ol {

namespace pc {

namespace {

constexpr int32_t mostThreads = 64;
constexpr size_t stackSize = 0x40000;
constexpr size_t pageSize = 0x1000;

Mod mods[mostPcMods];
Thread threads[mostThreads];
Thread *current; /* the one that runs right now */
libc::JumpPlace wayBack;
int64_t clock;
uint32_t lastId;
List<const PcFunction> hook;

/* --- Memory ------------------------------------------------------------------------------------------ */

constinit LuaHeap heap;
const uint8_t *heapStart; /* to notice a new game */

const ModRoom &room() {
    return host()->mods;
}

bool isHeapReady() {
    if (!room().bytes) {
        return false;
    }
    if (heapStart != room().bytes) {
        heapStart = room().bytes;
        heap.reset(room().bytes, room().size);
    }
    return true;
}

/* What a mod gets has this in front of it. */
struct alignas(16) Part {
    Part *before;
    Part *next;
    Mod *owner;
    size_t size;
};

void *allocateFor(Mod &mod, size_t size) {
    if (size > room().size) {
        return nullptr;
    }
    auto *const part = static_cast<Part *>(heap.allocate(sizeof(Part) + size));
    if (!part) {
        return nullptr;
    }
    auto *const first = static_cast<Part *>(mod.parts);
    *part = {.before = nullptr, .next = first, .owner = &mod, .size = size};
    if (first) {
        first->before = part;
    }
    mod.parts = part;
    return part + 1;
}

Part *partOf(const void *memory) {
    return static_cast<Part *>(const_cast<void *>(memory)) - 1;
}

void releasePart(Part *part) {
    if (part->next) {
        part->next->before = part->before;
    }
    if (part->before) {
        part->before->next = part->next;
    } else {
        part->owner->parts = part->next;
    }
    heap.free(part);
}

/* --- Threads ----------------------------------------------------------------------------------------- */

/* What it leaves behind is of no use to anybody. */
void freeThread(Thread &thread) {
#if __has_feature(address_sanitizer)
    __asan_unpoison_memory_region(thread.stack, stackSize);
#endif
    heap.free(thread.stack);
    thread = {};
}

[[noreturn]] void leave() {
    current = nullptr;
    libc::olJump(&wayBack, 1);
}

/* The memory that each thread has for itself. All are addresses, and `functions` is a list of what to call first. */
struct __attribute__((packed)) TlsTable {
    uint64_t start;
    uint64_t end;
    uint64_t index;
    uint64_t functions;
    uint32_t zeros;
};

/* The place of an address in the file, or nullptr when it is not inside, or not where a number can be. */
template <typename T> T *placeOf(const Image &image, uint64_t address) {
    const uint64_t place = address - reinterpret_cast<uint64_t>(image.bytes);
    return address % alignof(T) == 0 ? image.at<T>(place) : nullptr;
}

const TlsTable *tlsOf(const Image &image) {
    const Directory &directory = image.directory(DirectoryId::Tls);
    return directory.size != 0 ? image.at<TlsTable>(directory.place) : nullptr;
}

/* The start of a thread, on its own stack. */
void runThread(void *data, void * /*before*/) {
    auto &thread = *static_cast<Thread *>(data);
    thread.main(thread.data);
    leaveThread(0);
}

/* Lets a thread run until it waits or ends. */
void enter(Thread &thread) {
    if (libc::olSaveJump(&wayBack) != 0) {
        return;
    }
    current = &thread;
    if (!thread.isStarted) {
        thread.isStarted = true;
        libc::olRunOnStack(runThread, &thread, thread.stack + stackSize);
    }
    libc::olJump(&thread.place, 1);
}

/* --- The start of a mod ------------------------------------------------------------------------------- */

using LibraryMain = int32_t OL_PC(void *module, uint32_t reason, void *reserved);

/* What Windows does with a library that it loads, and then what the menu wants from it. */
void OL_PC runMod(void * /*data*/) {
    constexpr uint32_t attached = 1;
    Mod &mod = callingMod();
    loadSettings();
    if (const TlsTable *const table = tlsOf(mod.image)) {
        for (uint64_t at = table->functions;; at += sizeof(uint64_t)) {
            const uint64_t *const function = placeOf<uint64_t>(mod.image, at);
            if (!function || *function == 0) {
                break;
            }
            reinterpret_cast<LibraryMain *>(*function)(mod.image.bytes, attached, nullptr);
        }
    }
    const auto start = reinterpret_cast<LibraryMain *>(mod.image.bytes + mod.image.entry);
    if (mod.image.entry != 0 && start(mod.image.bytes, attached, nullptr) == 0) {
        failPcMod("It did not want to start");
    }
    for (;;) {
        for (int32_t i = 0; i < mod.jobCount; i++) {
            const PcJob job = mod.jobs[i];
            job.work(job);
        }
        mod.jobCount = 0;
        waitInPcMod(0);
    }
}

/* What a program finds at the start of a thread: the memory that each thread has for itself. */
bool makeThreadBlock(Mod &mod) {
    mod.block = static_cast<ThreadBlock *>(allocateFor(mod, sizeof(ThreadBlock)));
    auto *const process = static_cast<uint8_t *>(allocateFor(mod, pageSize));
    auto *const parts = static_cast<void **>(allocateFor(mod, sizeof(void *)));
    if (!mod.block || !process || !parts) {
        return false;
    }
    __builtin_memset(static_cast<void *>(mod.block), 0, sizeof(ThreadBlock));
    __builtin_memset(process, 0, pageSize);
    *parts = nullptr;
    mod.block->stackStart = UINT64_MAX; /* the threads share it, and the end only tells when a stack has to grow */
    mod.block->self = mod.block;
    mod.block->processId = 4;
    mod.block->threadId = 4;
    mod.block->tls = parts;
    mod.block->process = process;

    const TlsTable *const table = tlsOf(mod.image);
    if (!table) {
        return true;
    }
    constexpr uint32_t mostZeros = 0x100000;
    const uint64_t length = table->end - table->start;
    const uint8_t *const values = mod.image.at(table->start - reinterpret_cast<uint64_t>(mod.image.bytes), length);
    auto *const index = placeOf<uint32_t>(mod.image, table->index);
    if (!values || !index || table->zeros > mostZeros) {
        return false;
    }
    auto *const memory = static_cast<uint8_t *>(allocateFor(mod, length + table->zeros + 1));
    if (!memory) {
        return false;
    }
    __builtin_memcpy(memory, values, length);
    __builtin_memset(memory + length, 0, table->zeros);
    *index = 0;
    *parts = memory;
    return true;
}

/* --- Functions by name ---------------------------------------------------------------------------------- */

const void *findIn(List<const PcFunction> functions, const char *name) {
    for (const PcFunction &function : functions) {
        if (sameText(function.name, name)) {
            return function.address;
        }
    }
    return nullptr;
}

const void *findWindows(const char *name) {
    const List<const PcFunction> all[] = {windowsFunctions(), threadFunctions(), fileFunctions(), cFunctions(),
                                          mathFunctions()};
    for (const List<const PcFunction> &functions : all) {
        if (const void *const found = findIn(functions, name)) {
            return found;
        }
    }
    return nullptr;
}

/* Some hooks have names as C++ writes them, such as ?scriptWait@@YAXK@Z. */
const void *findHook(const char *name) {
    char plain[64];
    copyText(plain, name);
    if (*name == '?') {
        copyText(plain, name + 1);
        for (char &letter : plain) {
            letter = letter == '@' ? '\0' : letter;
        }
    }
    return findIn(hook, plain);
}

/* A mod with a function that is not here can still work, as long as it does not need it. */
void OL_PC callMissing(const char *name) {
    char text[sizeof(Mod::problem)];
    TextWriter(text).append("It needs ", name, ", which does not work here");
    failPcMod(text);
}

uint64_t OL_PC skipMissing(const char *name) {
    char text[160];
    TextWriter(text).append("[mods] ", callingMod().file, " asked for ", name, ", which does nothing here");
    log(text);
    return 0;
}

/* Makes a function that calls one of the above: mov rcx, name; mov rax, function; jmp rax. */
const void *makeMissing(Mod &mod, const char *name, const void *function) {
    constexpr size_t size = 22;
    auto *const code = static_cast<uint8_t *>(allocateFor(mod, size));
    if (code) {
        constexpr uint8_t setName[] = {0x48, 0xb9};
        constexpr uint8_t setFunction[] = {0x48, 0xb8};
        constexpr uint8_t jump[] = {0xff, 0xe0};
        __builtin_memcpy(code, setName, sizeof setName);
        __builtin_memcpy(code + 2, &name, sizeof name);
        __builtin_memcpy(code + 10, setFunction, sizeof setFunction);
        __builtin_memcpy(code + 12, &function, sizeof function);
        __builtin_memcpy(code + 20, jump, sizeof jump);
    }
    return code;
}

constexpr const char *otherHook = "It is made for another script hook. Only mods for ViceHook work";

const void *findImport(const char *library, const char *name, void *data) {
    auto &mod = *static_cast<Mod *>(data);
    TextWriter problem(mod.problem);
    const Library kind = kindOfLibrary(library);
    if (isSameFile(library, "ScriptHookV.dll")) {
        problem.append("It is a mod for GTA 5");
        return nullptr;
    }
    if (kind == Library::Refused && compareLetters(library, "scripthook", 10) == 0) {
        problem.append(otherHook);
        return nullptr;
    }
    if (kind == Library::Refused) {
        problem.append("It needs ", library, ", which the PS5 does not have");
        return nullptr;
    }
    if (const void *const function = findFunction(library, name)) {
        return function;
    }
    if (kind == Library::Other) {
        problem.append("Start ", library, " first: it needs ", name, " from it");
        return nullptr;
    }
    const void *const function = kind == Library::Hook ? reinterpret_cast<const void *>(skipMissing)
                                                       : reinterpret_cast<const void *>(callMissing);
    const void *const made = makeMissing(mod, name, function);
    if (!made) {
        problem.append("There is not enough memory for it");
    }
    return made;
}

/* Returns what is wrong, or nullptr. */
const char *load(Mod &mod, List<const uint8_t> file) {
    constexpr const char *noMemory = "There is not enough memory for it";
    const char *problem = nullptr;
    const uint32_t size = sizeOfImage(file, problem);
    if (problem) {
        return problem;
    }
    auto *const memory = static_cast<uint8_t *>(allocateFor(mod, size + pageSize));
    if (!memory) {
        return noMemory;
    }
    const uint64_t skipped = (pageSize - (reinterpret_cast<uint64_t>(memory) % pageSize)) % pageSize;
    __builtin_memset(memory, 0, size + pageSize);
    problem = mapImage(file, memory + skipped, mod.image);
    if (problem) {
        return problem;
    }
    if (mod.image.exported("shvi_plugin_load")) {
        return otherHook;
    }
    if (!makeThreadBlock(mod)) {
        return noMemory;
    }
    problem = connectImage(mod.image, findImport, &mod);
    if (problem) {
        return *problem != '\0' ? problem : mod.problem;
    }
    moveThreadReads(mod.image, *mod.block);
    return nullptr;
}

} // namespace

/* --- For the other parts ---------------------------------------------------------------------------------- */

Mod *findMod(int32_t mod) {
    return mod >= 0 && mod < mostPcMods && mods[mod].isUsed ? &mods[mod] : nullptr;
}

Mod &callingMod() {
    return mods[current->mod];
}

Thread &callingThread() {
    return *current;
}

Thread *findThread(uint32_t id) {
    for (Thread &thread : threads) {
        if (thread.isUsed && thread.id == id) {
            return &thread;
        }
    }
    return nullptr;
}

int64_t now() {
    return clock;
}

void leaveThread(uint32_t result) {
    current->result = result;
    current->isDone = true;
    leave();
}

void *allocate(size_t size) {
    return allocateFor(callingMod(), size);
}

void *allocateEmpty(size_t size) {
    void *const memory = allocate(size);
    if (memory) {
        __builtin_memset(memory, 0, size);
    }
    return memory;
}

size_t sizeOf(const void *memory) {
    return memory ? partOf(memory)->size : 0;
}

void release(void *memory) {
    if (memory) {
        releasePart(partOf(memory));
    }
}

void *resize(void *memory, size_t size) {
    void *const moved = allocate(size);
    if (moved && memory) {
        const size_t before = sizeOf(memory);
        __builtin_memcpy(moved, memory, before < size ? before : size);
        release(memory);
    }
    return moved;
}

void *allocateAligned(size_t size, size_t alignment) {
    alignment = alignment < sizeof(Part) ? sizeof(Part) : alignment;
    void *const memory = allocate(size + alignment + sizeof(void *));
    if (!memory) {
        return nullptr;
    }
    const uint64_t first = reinterpret_cast<uint64_t>(memory) + sizeof(void *) + alignment - 1;
    auto *const start = reinterpret_cast<uint8_t *>(first / alignment * alignment);
    __builtin_memcpy(start - sizeof memory, &memory, sizeof memory);
    return start;
}

void releaseAligned(void *memory) {
    if (memory) {
        void *part = nullptr;
        __builtin_memcpy(&part, static_cast<uint8_t *>(memory) - sizeof part, sizeof part);
        release(part);
    }
}

bool isSameFile(const char *path, const char *name) {
    const char *file = path;
    for (const char *at = path; *at != '\0'; at++) {
        file = *at == '/' || *at == '\\' ? at + 1 : file;
    }
    const size_t length = textLength(file);
    return length == textLength(name) && compareLetters(file, name, length) == 0;
}

Library kindOfLibrary(const char *name) {
    struct Known {
        const char *start;
        Library kind;
    };
    static constexpr Known all[] = {
        {"vicehook", Library::Hook},         {"scripthook", Library::Refused}, {"kernel", Library::Windows},
        {"user32", Library::Windows},        {"ntdll", Library::Windows},      {"api-ms-win-", Library::Windows},
        {"ext-ms-", Library::Windows},       {"ucrtbase", Library::Windows},   {"msvcrt", Library::Windows},
        {"vcruntime", Library::Windows},     {"msvcp", Library::Windows},      {"concrt", Library::Windows},
        {"advapi32", Library::Windows},      {"shell32", Library::Windows},    {"shlwapi", Library::Windows},
        {"ole32", Library::Windows},         {"oleaut32", Library::Windows},   {"winmm", Library::Windows},
        {"psapi", Library::Windows},         {"version", Library::Windows},    {"gdi32", Library::Windows},
        {"dbghelp", Library::Windows},       {"xinput", Library::Windows},     {"bcrypt", Library::Windows},
        {"imm32", Library::Windows},         {"comdlg32", Library::Windows},   {"d3d", Library::Refused},
        {"dxgi", Library::Refused},          {"d2d1", Library::Refused},       {"dwrite", Library::Refused},
        {"opengl32", Library::Refused},      {"vulkan", Library::Refused},     {"dinput", Library::Refused},
        {"ws2_32", Library::Refused},        {"wsock32", Library::Refused},    {"wininet", Library::Refused},
        {"winhttp", Library::Refused},       {"urlmon", Library::Refused},     {"mscoree", Library::Refused},
        {"windowscodecs", Library::Refused},
    };
    for (const Known &known : all) {
        if (compareLetters(name, known.start, textLength(known.start)) == 0) {
            return known.kind;
        }
    }
    return Library::Other;
}

const void *findFunction(const char *library, const char *name) {
    for (const Mod &mod : mods) {
        if (mod.isUsed && isSameFile(library, mod.file)) {
            return mod.image.exported(name);
        }
    }
    switch (kindOfLibrary(library)) {
    case Library::Hook:
        return findHook(name);
    case Library::Windows:
        return findWindows(name);
    default:
        return nullptr;
    }
}

} // namespace pc

/* --- For the menu --------------------------------------------------------------------------------------------- */

using namespace pc;

PcModSupport pcModSupport() {
    if (!host()->mods.isPossible) {
        return PcModSupport::HiddenCode;
    }
    return isHeapReady() ? PcModSupport::Ready : PcModSupport::NoRoom;
}

void setPcHook(List<const PcFunction> functions) {
    hook = functions;
}

uint8_t *takePcMemory(size_t size) {
    return isHeapReady() ? static_cast<uint8_t *>(heap.allocate(size)) : nullptr;
}

void freePcMemory(uint8_t *memory) {
    if (memory && isHeapReady()) {
        heap.free(memory);
    }
}

uint32_t addPcThread(int32_t mod, PcMain *main, void *data) {
    for (Thread &thread : threads) {
        if (thread.isUsed) {
            continue;
        }
        auto *const stack = static_cast<uint8_t *>(heap.allocate(stackSize));
        if (!stack) {
            return 0;
        }
        thread = {.isUsed = true, .mod = mod, .main = main, .data = data, .stack = stack, .wakeAt = clock};
        lastId += 4;
        thread.id = lastId;
        return thread.id;
    }
    return 0;
}

int32_t startPcMod(const char *fileName, List<const uint8_t> file, List<char> problem) {
    TextWriter out(problem.begin(), static_cast<size_t>(problem.size()));
    if (pcModSupport() != PcModSupport::Ready) {
        out.append("There is no room for mods");
        return noPcMod;
    }
    for (int32_t i = 0; i < mostPcMods; i++) {
        Mod &mod = mods[i];
        if (mod.isUsed) {
            continue;
        }
        mod = {};
        mod.isUsed = true;
        copyText(mod.file, fileName);
        const char *const wrong = load(mod, file);
        if (wrong || addPcThread(i, runMod, nullptr) == 0) {
            out.append(wrong ? wrong : "There is not enough memory for it");
            stopPcMod(i);
            return noPcMod;
        }
        mod.problem[0] = '\0';
        return i;
    }
    out.append("There are too many mods on");
    return noPcMod;
}

void stopPcMod(int32_t mod) {
    Mod *const stopped = findMod(mod);
    if (!stopped) {
        return;
    }
    for (Thread &thread : threads) {
        if (thread.isUsed && thread.mod == mod) {
            freeThread(thread);
        }
    }
    while (stopped->parts) {
        releasePart(static_cast<Part *>(stopped->parts));
    }
    *stopped = {};
}

const char *problemOfPcMod(int32_t mod) {
    const Mod *const found = findMod(mod);
    return found ? found->problem : "";
}

void runPcMods(int64_t time) {
    clock = time;
    if (!isHeapReady()) {
        return;
    }
    for (Thread &thread : threads) {
        const bool isFine = thread.isUsed && !thread.isDone && mods[thread.mod].problem[0] == '\0';
        if (isFine && thread.wakeAt <= clock) {
            enter(thread);
        }
        if (thread.isUsed && thread.isDone) {
            freeThread(thread);
        }
    }
    for (Mod &mod : mods) {
        if (mod.isUsed) {
            saveSettings(mod);
        }
    }
}

bool addPcJob(int32_t mod, const PcJob &job) {
    Mod *const found = findMod(mod);
    if (!found || found->jobCount == Mod::mostJobs) {
        return false;
    }
    found->jobs[found->jobCount++] = job;
    return true;
}

int32_t callingPcMod() {
    return current ? current->mod : noPcMod;
}

const char *nameOfPcMod(int32_t mod) {
    const Mod *const found = findMod(mod);
    return found ? found->file : "";
}

void waitInPcMod(uint32_t milliseconds) {
    Thread &thread = *current;
    thread.wakeAt = clock + int64_t{milliseconds};
    if (libc::olSaveJump(&thread.place) == 0) {
        leave();
    }
}

void failPcMod(const char *problem) {
    char text[sizeof(Mod::problem)]; /* it may be a part of the mod's own text */
    copyText(text, problem);
    copyText(callingMod().problem, text);
    leaveThread(0);
}

void callOnGameStack(void (*work)(void *data), void *data) {
    struct Call {
        void (*work)(void *data);
        void *data;
    } call = {.work = work, .data = data};
    if (!current) {
        work(data);
        return;
    }
    constexpr int32_t stackRegister = 6;
    constexpr uint64_t distance = 0x100;
    libc::olRunOnStack(
        [](void *inner, void * /*before*/) {
            const auto &wanted = *static_cast<const Call *>(inner);
            wanted.work(wanted.data);
        },
        &call, reinterpret_cast<void *>(wayBack.registers[stackRegister] - distance));
}

void *findGameNative(uint64_t id) {
    int32_t first = 0;
    int32_t last = host()->mods.nativeCount - 1;
    while (first <= last) {
        const int32_t middle = first + ((last - first) / 2);
        const GameNative &native = host()->mods.natives[middle];
        if (native.id == id) {
            return reinterpret_cast<void *>(native.handler);
        }
        if (native.id < id) {
            first = middle + 1;
        } else {
            last = middle - 1;
        }
    }
    return nullptr;
}

int32_t countGameNatives() {
    return host()->mods.nativeCount;
}

} // namespace ol
