#include "core/pc_mods.hpp"
#include "ol/game.hpp"

/* The functions of Windows for threads, for waiting and for what only one of them may do. Only one thread runs at a
 * time, and the others go on when it waits, so nothing here needs a lock. */

namespace ol::pc {

namespace {

constexpr int32_t yes = 1;
constexpr int32_t no = 0;

/* --- Threads ----------------------------------------------------------------------------------------- */

using ThreadMain = uint32_t OL_PC(void *data);

struct ThreadStart {
    ThreadMain *main;
    void *data;
};

void OL_PC runThread(void *data) {
    const ThreadStart start = *static_cast<ThreadStart *>(data);
    release(data);
    leaveThread(start.main(start.data));
}

void *OL_PC createThread(void * /*security*/, uint64_t /*stackSize*/, ThreadMain *main, void *data, uint32_t /*flags*/,
                         uint32_t *id) {
    auto *const start = static_cast<ThreadStart *>(allocate(sizeof(ThreadStart)));
    Object *const thread = makeObject(Object::Kind::Thread);
    if (!start || !thread) {
        return nullptr;
    }
    *start = {.main = main, .data = data};
    thread->thread = addPcThread(callingPcMod(), runThread, start);
    if (id) {
        *id = thread->thread;
    }
    return thread->thread != 0 ? thread : nullptr;
}

/* The one of the C library returns nothing. */
uint64_t OL_PC beginThread(ThreadMain *main, uint32_t stackSize, void *data) {
    return reinterpret_cast<uint64_t>(createThread(nullptr, stackSize, main, data, 0, nullptr));
}

void OL_PC exitThread(uint32_t result) {
    leaveThread(result);
}

void OL_PC freeLibraryAndExitThread(void * /*module*/, uint32_t result) {
    leaveThread(result);
}

uint32_t OL_PC currentThreadId() {
    return callingThread().id;
}

void *OL_PC currentThread() {
    return reinterpret_cast<void *>(-2);
}

uint32_t OL_PC threadIdOf(void *handle) {
    const Object *const thread = objectOf(handle);
    return thread ? thread->thread : callingThread().id;
}

int32_t OL_PC exitCodeOfThread(void *handle, uint32_t *result) {
    constexpr uint32_t stillRunning = 259;
    const Object *const thread = objectOf(handle);
    *result = !thread || findThread(thread->thread) ? stillRunning : 0;
    return yes;
}

void OL_PC sleep(uint32_t milliseconds) {
    waitInPcMod(milliseconds);
}

uint32_t OL_PC sleepEx(uint32_t milliseconds, int32_t /*isAlertable*/) {
    waitInPcMod(milliseconds);
    return 0;
}

int32_t OL_PC switchToThread() {
    waitInPcMod(0);
    return yes;
}

uint32_t OL_PC resumeThread(void * /*handle*/) {
    return 0;
}

int32_t OL_PC acceptThread(void * /*handle*/, uint64_t /*value*/) {
    return yes;
}

/* --- Things to wait for --------------------------------------------------------------------------------- */

constexpr uint32_t waitDone = 0;
constexpr uint32_t waitTooLong = 0x102;
constexpr uint32_t waitFailed = 0xffffffff;

bool isReady(const Object &object) {
    switch (object.kind) {
    case Object::Kind::Thread:
        return !findThread(object.thread);
    case Object::Kind::Event:
        return object.isSet;
    case Object::Kind::Mutex:
        return object.count == 0 || object.thread == callingThread().id;
    case Object::Kind::Semaphore:
        return object.count > 0;
    default:
        return true;
    }
}

void take(Object &object) {
    if (object.kind == Object::Kind::Event && !object.staysSet) {
        object.isSet = false;
    } else if (object.kind == Object::Kind::Mutex) {
        object.thread = callingThread().id;
        object.count++;
    } else if (object.kind == Object::Kind::Semaphore) {
        object.count--;
    }
}

uint32_t OL_PC waitForOne(void *handle, uint32_t patience) {
    Object *const object = objectOf(handle);
    if (!object) {
        return waitFailed;
    }
    if (!waitUntil([&] { return isReady(*object); }, patience)) {
        return waitTooLong;
    }
    take(*object);
    return waitDone;
}

uint32_t OL_PC waitForOneEx(void *handle, uint32_t patience, int32_t /*isAlertable*/) {
    return waitForOne(handle, patience);
}

uint32_t OL_PC waitForSeveral(uint32_t size, void *const *handles, int32_t needsAll, uint32_t patience) {
    uint32_t found = 0;
    const auto areReady = [&] {
        uint32_t ready = 0;
        for (uint32_t i = 0; i < size; i++) {
            const Object *const object = objectOf(handles[i]);
            if (!object || isReady(*object)) {
                found = ready == 0 ? i : found;
                ready++;
            }
        }
        return needsAll != 0 ? ready == size : ready > 0;
    };
    if (!waitUntil(areReady, patience)) {
        return waitTooLong;
    }
    for (uint32_t i = needsAll != 0 ? 0 : found; i < (needsAll != 0 ? size : found + 1); i++) {
        if (Object *const object = objectOf(handles[i])) {
            take(*object);
        }
    }
    return needsAll != 0 ? waitDone : waitDone + found;
}

void *OL_PC createEvent(void * /*security*/, int32_t staysSet, int32_t isSet, const void * /*name*/) {
    Object *const event = makeObject(Object::Kind::Event);
    if (event) {
        event->staysSet = staysSet != 0;
        event->isSet = isSet != 0;
    }
    return event;
}

void *OL_PC createEventEx(void * /*security*/, const void * /*name*/, uint32_t flags, uint32_t /*access*/) {
    return createEvent(nullptr, static_cast<int32_t>(flags & 1U), static_cast<int32_t>(flags & 2U), nullptr);
}

int32_t OL_PC setEvent(void *handle) {
    Object *const event = objectOf(handle);
    if (event) {
        event->isSet = true;
    }
    return event ? yes : no;
}

int32_t OL_PC resetEvent(void *handle) {
    Object *const event = objectOf(handle);
    if (event) {
        event->isSet = false;
    }
    return event ? yes : no;
}

void *OL_PC createMutex(void * /*security*/, int32_t isTaken, const void * /*name*/) {
    setLastError(0); /* there is no other one with this name */
    Object *const mutex = makeObject(Object::Kind::Mutex);
    if (mutex && isTaken != 0) {
        take(*mutex);
    }
    return mutex;
}

int32_t OL_PC releaseMutex(void *handle) {
    Object *const mutex = objectOf(handle);
    if (mutex && mutex->count > 0) {
        mutex->count--;
    }
    return mutex ? yes : no;
}

void *OL_PC createSemaphore(void * /*security*/, int32_t start, int32_t most, const void * /*name*/) {
    Object *const semaphore = makeObject(Object::Kind::Semaphore);
    if (semaphore) {
        semaphore->count = start;
        semaphore->most = most;
    }
    return semaphore;
}

int32_t OL_PC releaseSemaphore(void *handle, int32_t more, int32_t *before) {
    Object *const semaphore = objectOf(handle);
    if (!semaphore || semaphore->count + more > semaphore->most) {
        return no;
    }
    if (before) {
        *before = semaphore->count;
    }
    semaphore->count += more;
    return yes;
}

/* --- Critical sections ------------------------------------------------------------------------------------- */

/* The mod keeps 40 bytes for it. */
struct CriticalSection {
    uint64_t unknown;
    uint32_t count;
    uint32_t owner;
};

void OL_PC makeSection(CriticalSection *section) {
    *section = {};
}

int32_t OL_PC makeSectionWithCount(CriticalSection *section, uint32_t /*spins*/) {
    *section = {};
    return yes;
}

int32_t OL_PC makeSectionEx(CriticalSection *section, uint32_t /*spins*/, uint32_t /*flags*/) {
    *section = {};
    return yes;
}

int32_t OL_PC tryEnterSection(CriticalSection *section) {
    if (section->count != 0 && section->owner != callingThread().id) {
        return no;
    }
    section->owner = callingThread().id;
    section->count++;
    return yes;
}

void OL_PC enterSection(CriticalSection *section) {
    waitUntil([&] { return tryEnterSection(section) != 0; });
}

void OL_PC leaveSection(CriticalSection *section) {
    section->count -= section->count > 0 ? 1 : 0;
}

/* --- Slim locks and what can wake others -------------------------------------------------------------------- */

constexpr uint64_t takenAlone = UINT64_MAX;

int32_t OL_PC tryLockAlone(uint64_t *lock) {
    if (*lock != 0) {
        return no;
    }
    *lock = takenAlone;
    return yes;
}

void OL_PC lockAlone(uint64_t *lock) {
    waitUntil([&] { return tryLockAlone(lock) != 0; });
}

void OL_PC unlockAlone(uint64_t *lock) {
    *lock = 0;
}

int32_t OL_PC tryLockShared(uint64_t *lock) {
    if (*lock == takenAlone) {
        return no;
    }
    ++*lock;
    return yes;
}

void OL_PC lockShared(uint64_t *lock) {
    waitUntil([&] { return tryLockShared(lock) != 0; });
}

void OL_PC unlockShared(uint64_t *lock) {
    *lock -= *lock != 0 ? 1 : 0;
}

/* For all that start as zeros. */
void OL_PC makeEmpty(uint64_t *place) {
    *place = 0;
}

void OL_PC wake(uint64_t *condition) {
    ++*condition;
}

/* It may wake up without a reason, and programs know that. */
bool waitForCondition(const uint64_t *condition, uint32_t patience) {
    constexpr uint32_t tooLong = 1460;
    const uint64_t before = *condition;
    const bool isAwake = waitUntil([&] { return *condition != before; }, patience);
    setLastError(isAwake ? 0 : tooLong);
    return isAwake;
}

int32_t OL_PC waitWithSection(uint64_t *condition, CriticalSection *section, uint32_t patience) {
    leaveSection(section);
    const bool isAwake = waitForCondition(condition, patience);
    enterSection(section);
    return isAwake ? yes : no;
}

int32_t OL_PC waitWithLock(uint64_t *condition, uint64_t *lock, uint32_t patience, uint32_t flags) {
    const bool isShared = (flags & 1U) != 0;
    isShared ? unlockShared(lock) : unlockAlone(lock);
    const bool isAwake = waitForCondition(condition, patience);
    isShared ? lockShared(lock) : lockAlone(lock);
    return isAwake ? yes : no;
}

int32_t OL_PC waitOnAddress(const void *address, const void *before, uint64_t size, uint32_t patience) {
    return waitUntil([&] { return __builtin_memcmp(address, before, size) != 0; }, patience) ? yes : no;
}

void OL_PC wakeByAddress(void * /*address*/) {}

/* --- Once ---------------------------------------------------------------------------------------------------- */

constexpr uint64_t isWorking = 1;
constexpr uint64_t isReadyBit = 2;
constexpr uint64_t stateBits = 3;

int32_t OL_PC beginOnce(uint64_t *once, uint32_t /*flags*/, int32_t *isPending, void **data) {
    waitUntil([&] { return (*once & stateBits) != isWorking; });
    const bool isDone = (*once & stateBits) == isReadyBit;
    *isPending = isDone ? no : yes;
    if (!isDone) {
        *once = isWorking;
    } else if (data) {
        *data = reinterpret_cast<void *>(*once & ~stateBits);
    }
    return yes;
}

int32_t OL_PC completeOnce(uint64_t *once, uint32_t flags, void *data) {
    constexpr uint32_t hasFailed = 4;
    *once = (flags & hasFailed) != 0 ? 0 : (reinterpret_cast<uint64_t>(data) & ~stateBits) | isReadyBit;
    return yes;
}

int32_t OL_PC runOnce(uint64_t *once, int32_t(OL_PC *work)(uint64_t *once, void *value, void **data), void *value,
                      void **data) {
    int32_t isPending = no;
    void *made = nullptr;
    beginOnce(once, 0, &isPending, data);
    if (isPending == no) {
        return yes;
    }
    if (work(once, value, &made) == 0) {
        *once = 0;
        return no;
    }
    if (data) {
        *data = made;
    }
    return completeOnce(once, 0, made);
}

/* --- Values that each thread has for itself ------------------------------------------------------------------ */

/* The threads of a mod share them here, as the scripts of a hook do. */
constexpr uint32_t noTls = 0xffffffff;

uint32_t OL_PC takeTls() {
    Mod &mod = callingMod();
    for (int32_t i = 0; i < Mod::mostTls; i++) {
        if (!mod.isTlsUsed[i]) {
            mod.isTlsUsed[i] = true;
            mod.tls[i] = 0;
            return static_cast<uint32_t>(i);
        }
    }
    return noTls;
}

uint32_t OL_PC takeTlsWithEnd(void * /*atEnd*/) {
    return takeTls();
}

int32_t OL_PC freeTls(uint32_t place) {
    if (place < uint32_t{Mod::mostTls}) {
        callingMod().isTlsUsed[place] = false;
    }
    return yes;
}

uint64_t OL_PC readTls(uint32_t place) {
    setLastError(0);
    return place < uint32_t{Mod::mostTls} ? callingMod().tls[place] : 0;
}

int32_t OL_PC writeTls(uint32_t place, uint64_t value) {
    if (place >= uint32_t{Mod::mostTls}) {
        return no;
    }
    callingMod().tls[place] = value;
    return yes;
}

/* --- Lists that several threads use at once --------------------------------------------------------------------- */

struct ListEntry {
    ListEntry *next;
};

struct alignas(16) ListStart {
    ListEntry *first;
    uint64_t size;
};

void OL_PC makeList(ListStart *list) {
    *list = {};
}

ListEntry *OL_PC emptyList(ListStart *list) {
    ListEntry *const first = list->first;
    *list = {};
    return first;
}

ListEntry *OL_PC pushEntry(ListStart *list, ListEntry *entry) {
    ListEntry *const before = list->first;
    entry->next = before;
    list->first = entry;
    list->size++;
    return before;
}

ListEntry *OL_PC popEntry(ListStart *list) {
    ListEntry *const first = list->first;
    if (first) {
        list->first = first->next;
        list->size--;
    }
    return first;
}

uint16_t OL_PC sizeOfList(const ListStart *list) {
    return static_cast<uint16_t>(list->size);
}

/* --- The same for C++ --------------------------------------------------------------------------------------------- */

/* Each has room for more than this. */
int32_t OL_PC makeCppMutex(CriticalSection *mutex, int32_t /*flags*/) {
    *mutex = {};
    return 0;
}

int32_t OL_PC lockCppMutex(CriticalSection *mutex) {
    enterSection(mutex);
    return 0;
}

int32_t OL_PC tryLockCppMutex(CriticalSection *mutex) {
    constexpr int32_t busy = 3;
    return tryEnterSection(mutex) != 0 ? 0 : busy;
}

int32_t OL_PC unlockCppMutex(CriticalSection *mutex) {
    leaveSection(mutex);
    return 0;
}

int32_t OL_PC makeCppCondition(uint64_t *condition) {
    *condition = 0;
    return 0;
}

int32_t OL_PC wakeCppCondition(uint64_t *condition) {
    wake(condition);
    return 0;
}

int32_t OL_PC waitCppCondition(uint64_t *condition, CriticalSection *mutex) {
    waitWithSection(condition, mutex, forever);
    return 0;
}

struct CppThread {
    void *handle;
    uint32_t id;
};

int32_t OL_PC joinCppThread(const CppThread *thread, int32_t *result) {
    waitUntil([&] { return !findThread(thread->id); });
    if (result) {
        *result = 0;
    }
    return 0;
}

int32_t OL_PC detachCppThread(const CppThread * /*thread*/) {
    return 0;
}

uint32_t OL_PC countProcessors() {
    return 1;
}

} // namespace

List<const PcFunction> threadFunctions() {
    static const PcFunction all[] = {
        OL_PC_ENTRY("CreateThread", createThread),
        OL_PC_ENTRY("_beginthreadex", createThread),
        OL_PC_ENTRY("_beginthread", beginThread),
        OL_PC_ENTRY("ExitThread", exitThread),
        OL_PC_ENTRY("_endthreadex", exitThread),
        OL_PC_ENTRY("_endthread", exitThread),
        OL_PC_ENTRY("FreeLibraryAndExitThread", freeLibraryAndExitThread),
        OL_PC_ENTRY("GetCurrentThreadId", currentThreadId),
        OL_PC_ENTRY("_Thrd_id", currentThreadId),
        OL_PC_ENTRY("GetCurrentThread", currentThread),
        OL_PC_ENTRY("GetThreadId", threadIdOf),
        OL_PC_ENTRY("GetExitCodeThread", exitCodeOfThread),
        OL_PC_ENTRY("ResumeThread", resumeThread),
        OL_PC_ENTRY("SuspendThread", resumeThread),
        OL_PC_ENTRY("SetThreadPriority", acceptThread),
        OL_PC_ENTRY("SetThreadDescription", resumeThread),
        OL_PC_ENTRY("SetThreadAffinityMask", acceptThread),
        OL_PC_ENTRY("DisableThreadLibraryCalls", acceptThread),
        OL_PC_ENTRY("Sleep", sleep),
        OL_PC_ENTRY("SleepEx", sleepEx),
        OL_PC_ENTRY("SwitchToThread", switchToThread),
        OL_PC_ENTRY("_Thrd_yield", switchToThread),
        OL_PC_ENTRY("WaitForSingleObject", waitForOne),
        OL_PC_ENTRY("WaitForSingleObjectEx", waitForOneEx),
        OL_PC_ENTRY("WaitForMultipleObjects", waitForSeveral),
        OL_PC_ENTRY("CreateEventA", createEvent),
        OL_PC_ENTRY("CreateEventW", createEvent),
        OL_PC_ENTRY("CreateEventExA", createEventEx),
        OL_PC_ENTRY("CreateEventExW", createEventEx),
        OL_PC_ENTRY("SetEvent", setEvent),
        OL_PC_ENTRY("ResetEvent", resetEvent),
        OL_PC_ENTRY("CreateMutexA", createMutex),
        OL_PC_ENTRY("CreateMutexW", createMutex),
        OL_PC_ENTRY("ReleaseMutex", releaseMutex),
        OL_PC_ENTRY("CreateSemaphoreA", createSemaphore),
        OL_PC_ENTRY("CreateSemaphoreW", createSemaphore),
        OL_PC_ENTRY("CreateSemaphoreExW", createSemaphore),
        OL_PC_ENTRY("ReleaseSemaphore", releaseSemaphore),
        OL_PC_ENTRY("InitializeCriticalSection", makeSection),
        OL_PC_ENTRY("InitializeCriticalSectionAndSpinCount", makeSectionWithCount),
        OL_PC_ENTRY("InitializeCriticalSectionEx", makeSectionEx),
        OL_PC_ENTRY("DeleteCriticalSection", makeSection),
        OL_PC_ENTRY("EnterCriticalSection", enterSection),
        OL_PC_ENTRY("TryEnterCriticalSection", tryEnterSection),
        OL_PC_ENTRY("LeaveCriticalSection", leaveSection),
        OL_PC_ENTRY("InitializeSRWLock", makeEmpty),
        OL_PC_ENTRY("AcquireSRWLockExclusive", lockAlone),
        OL_PC_ENTRY("TryAcquireSRWLockExclusive", tryLockAlone),
        OL_PC_ENTRY("ReleaseSRWLockExclusive", unlockAlone),
        OL_PC_ENTRY("AcquireSRWLockShared", lockShared),
        OL_PC_ENTRY("TryAcquireSRWLockShared", tryLockShared),
        OL_PC_ENTRY("ReleaseSRWLockShared", unlockShared),
        OL_PC_ENTRY("InitializeConditionVariable", makeEmpty),
        OL_PC_ENTRY("WakeConditionVariable", wake),
        OL_PC_ENTRY("WakeAllConditionVariable", wake),
        OL_PC_ENTRY("SleepConditionVariableCS", waitWithSection),
        OL_PC_ENTRY("SleepConditionVariableSRW", waitWithLock),
        OL_PC_ENTRY("WaitOnAddress", waitOnAddress),
        OL_PC_ENTRY("WakeByAddressSingle", wakeByAddress),
        OL_PC_ENTRY("WakeByAddressAll", wakeByAddress),
        OL_PC_ENTRY("InitOnceInitialize", makeEmpty),
        OL_PC_ENTRY("InitOnceBeginInitialize", beginOnce),
        OL_PC_ENTRY("InitOnceComplete", completeOnce),
        OL_PC_ENTRY("InitOnceExecuteOnce", runOnce),
        OL_PC_ENTRY("TlsAlloc", takeTls),
        OL_PC_ENTRY("TlsFree", freeTls),
        OL_PC_ENTRY("TlsGetValue", readTls),
        OL_PC_ENTRY("TlsSetValue", writeTls),
        OL_PC_ENTRY("FlsAlloc", takeTlsWithEnd),
        OL_PC_ENTRY("FlsFree", freeTls),
        OL_PC_ENTRY("FlsGetValue", readTls),
        OL_PC_ENTRY("FlsSetValue", writeTls),
        OL_PC_ENTRY("InitializeSListHead", makeList),
        OL_PC_ENTRY("InterlockedFlushSList", emptyList),
        OL_PC_ENTRY("InterlockedPushEntrySList", pushEntry),
        OL_PC_ENTRY("InterlockedPopEntrySList", popEntry),
        OL_PC_ENTRY("QueryDepthSList", sizeOfList),
        OL_PC_ENTRY("_Mtx_init_in_situ", makeCppMutex),
        OL_PC_ENTRY("_Mtx_destroy_in_situ", makeSection),
        OL_PC_ENTRY("_Mtx_lock", lockCppMutex),
        OL_PC_ENTRY("_Mtx_trylock", tryLockCppMutex),
        OL_PC_ENTRY("_Mtx_unlock", unlockCppMutex),
        OL_PC_ENTRY("_Cnd_init_in_situ", makeCppCondition),
        OL_PC_ENTRY("_Cnd_destroy_in_situ", makeEmpty),
        OL_PC_ENTRY("_Cnd_signal", wakeCppCondition),
        OL_PC_ENTRY("_Cnd_broadcast", wakeCppCondition),
        OL_PC_ENTRY("_Cnd_wait", waitCppCondition),
        OL_PC_ENTRY("_Cnd_do_broadcast_at_thread_exit", switchToThread),
        OL_PC_ENTRY("_Thrd_join", joinCppThread),
        OL_PC_ENTRY("_Thrd_detach", detachCppThread),
        OL_PC_ENTRY("_Thrd_hardware_concurrency", countProcessors),
    };
    return all;
}

} // namespace ol::pc
