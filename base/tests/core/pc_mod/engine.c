/* A mod for the tests, which tries what mods use of Windows and of the C library. It tells the test about everything
 * that is not as it would be on a PC. Build it again after a change:
 *
 *     python3 base/tools/build_pc_mod.py base/tests/core/pc_mod/engine.c base/tests/core/pc_mod/engine.inc
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#define IMPORT(library, result, name, arguments) __declspec(dllimport) result name arguments

typedef void *HANDLE;

IMPORT(ViceHook, void, report, (const char *what, int line));
IMPORT(ViceHook, void, step, (int number));
IMPORT(ViceHook, int, unknownFunction, (int value));
IMPORT(KERNEL32, HANDLE, CreateThread, (void *security, size_t stack, uint32_t (*main)(void *), void *data,
                                        uint32_t flags, uint32_t *id));
IMPORT(KERNEL32, uint32_t, WaitForSingleObject, (HANDLE handle, uint32_t patience));
IMPORT(KERNEL32, HANDLE, CreateEventA, (void *security, int staysSet, int isSet, const char *name));
IMPORT(KERNEL32, int, SetEvent, (HANDLE handle));
IMPORT(KERNEL32, int, CloseHandle, (HANDLE handle));
IMPORT(KERNEL32, void, Sleep, (uint32_t milliseconds));
IMPORT(KERNEL32, uint64_t, GetTickCount64, (void));
IMPORT(KERNEL32, uint32_t, GetLastError, (void));
IMPORT(KERNEL32, void, SetLastError, (uint32_t error));
IMPORT(KERNEL32, HANDLE, GetModuleHandleA, (const char *name));
IMPORT(KERNEL32, void *, GetProcAddress, (HANDLE library, const char *name));
IMPORT(KERNEL32, uint32_t, GetModuleFileNameA, (HANDLE library, char *out, uint32_t size));
IMPORT(KERNEL32, void, InitializeCriticalSection, (void *section));
IMPORT(KERNEL32, void, EnterCriticalSection, (void *section));
IMPORT(KERNEL32, void, LeaveCriticalSection, (void *section));
IMPORT(KERNEL32, uint32_t, GetPrivateProfileIntA, (const char *section, const char *key, int otherwise,
                                                   const char *path));
IMPORT(KERNEL32, uint32_t, GetPrivateProfileStringA, (const char *section, const char *key, const char *otherwise,
                                                      char *out, uint32_t size, const char *path));
IMPORT(KERNEL32, int, WritePrivateProfileStringA, (const char *section, const char *key, const char *value,
                                                   const char *path));
IMPORT(KERNEL32, int, MultiByteToWideChar, (uint32_t page, uint32_t flags, const char *text, int length, wchar_t *out,
                                            int size));
IMPORT(KERNEL32, int, SomethingOfNoUse, (void));
IMPORT(KERNEL32, void *, VirtualAlloc, (void *place, size_t size, uint32_t kind, uint32_t rights));
IMPORT(KERNEL32, int, VirtualFree, (void *place, size_t size, uint32_t kind));
IMPORT(USER32, int16_t, GetAsyncKeyState, (int key));
IMPORT(VCRUNTIME140, void *, memcpy, (void *out, const void *from, size_t size));
IMPORT(VCRUNTIME140, void *, memset, (void *out, int value, size_t size));
IMPORT(ucrtbase, void *, malloc, (size_t size));
IMPORT(ucrtbase, void *, realloc, (void *memory, size_t size));
IMPORT(ucrtbase, void, free, (void *memory));
IMPORT(ucrtbase, int, strcmp, (const char *a, const char *b));
IMPORT(ucrtbase, int, wcscmp, (const wchar_t *a, const wchar_t *b));
IMPORT(ucrtbase, char *, strtok, (char *text, const char *between));
IMPORT(ucrtbase, long, strtol, (const char *text, char **end, int base));
IMPORT(ucrtbase, double, pow, (double x, double y));
IMPORT(ucrtbase, float, sinf, (float x));
IMPORT(ucrtbase, double, floor, (double x));
IMPORT(ucrtbase, void, qsort, (void *all, size_t count, size_t size, int (*compare)(const void *, const void *)));
IMPORT(ucrtbase, int, __stdio_common_vsprintf, (uint64_t options, char *out, size_t size, const char *format,
                                                void *language, va_list arguments));
IMPORT(ucrtbase, int, __stdio_common_vsscanf, (uint64_t options, const char *text, size_t size, const char *format,
                                               void *language, va_list arguments));
IMPORT(ucrtbase, void *, fopen, (const char *path, const char *mode));
IMPORT(ucrtbase, int, fclose, (void *file));
IMPORT(ucrtbase, size_t, fwrite, (const void *bytes, size_t size, size_t count, void *file));
IMPORT(ucrtbase, char *, fgets, (char *out, int size, void *file));

int _fltused = 1;

/* --- Memory that each thread has for itself --------------------------------------------------------------- */

#pragma section(".tls", read, write)
#pragma section(".tls$ZZZ", read, write)
#pragma section(".CRT$XLA", read)
#pragma section(".CRT$XLB", read)
#pragma section(".CRT$XLZ", read)

static int callbacks;
static void onThread(void *module, uint32_t reason, void *reserved) {
    (void)module, (void)reserved;
    callbacks += reason == 1 ? 1 : 0;
}

typedef void (*ThreadCallback)(void *, uint32_t, void *);
unsigned int _tls_index = 7;
__declspec(allocate(".tls")) char _tls_start = 0;
__declspec(allocate(".tls$ZZZ")) char _tls_end = 0;
__declspec(allocate(".CRT$XLA")) const ThreadCallback firstCallback = 0;
__declspec(allocate(".CRT$XLB")) const ThreadCallback callback = onThread;
__declspec(allocate(".CRT$XLZ")) const ThreadCallback lastCallback = 0;
const struct {
    void *start, *end;
    unsigned int *index;
    const ThreadCallback *callbacks;
    uint32_t zeros, flags;
} _tls_used = {&_tls_start, &_tls_end, &_tls_index, &firstCallback + 1, 0, 0};

static __declspec(thread) int own = 42;

/* --- Checks ------------------------------------------------------------------------------------------------ */

#define CHECK(what)                                                                                                    \
    do {                                                                                                               \
        if (!(what)) {                                                                                                 \
            report(#what, __LINE__);                                                                                   \
        }                                                                                                              \
    } while (0)

static int print(char *out, size_t size, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int length = __stdio_common_vsprintf(2, out, size, format, 0, arguments);
    va_end(arguments);
    return length;
}

static int scan(const char *text, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int found = __stdio_common_vsscanf(0, text, (size_t)-1, format, 0, arguments);
    va_end(arguments);
    return found;
}

static int isNear(double a, double b) {
    return a - b < 0.0001 && b - a < 0.0001;
}

static void checkText(void) {
    char text[96];
    CHECK(print(text, sizeof text, "%d %s %.2f %x", -5, "five", 2.5, 255) == 15);
    CHECK(strcmp(text, "-5 five 2.50 ff") == 0);
    CHECK(print(text, 5, "%s", "too long") == 8 && strcmp(text, "too ") == 0);
    CHECK(print(text, sizeof text, "%lld|%lu|%I64d|%5d|%-4d|%c|%%", 1ll << 40, 7ul, -2ll, 12, 3, 'x') == 33);
    CHECK(strcmp(text, "1099511627776|7|-2|   12|3   |x|%") == 0);
    CHECK(print(text, sizeof text, "%ls and %S and %s", L"wide", L"more", (char *)0) == 24);
    CHECK(strcmp(text, "wide and more and (null)") == 0);
    CHECK(print(text, sizeof text, "%d %d %d %d %d %d %g %g", 1, 2, 3, 4, 5, 6, 0.5, 1e20) == 21);
    CHECK(strcmp(text, "1 2 3 4 5 6 0.5 1e+20") == 0);

    int whole = 0;
    float part = 0;
    double longPart = 0;
    char word[8] = "";
    CHECK(scan("12, 1.5 0.25 word]", "%d, %f %lf %7[a-z]", &whole, &part, &longPart, word) == 4);
    CHECK(whole == 12 && isNear(part, 1.5) && isNear(longPart, 0.25) && strcmp(word, "word") == 0);
    CHECK(scan("ff x", "%x %d", &whole, &whole) == 1 && whole == 255);

    char list[] = "one, two,,three";
    CHECK(strcmp(strtok(list, ", "), "one") == 0);
    CHECK(strcmp(strtok(0, ", "), "two") == 0);
    CHECK(strcmp(strtok(0, ", "), "three") == 0);
    CHECK(strtok(0, ", ") == 0);
    char *end = 0;
    CHECK(strtol("0x1F rest", &end, 0) == 31 && *end == ' ');
    CHECK(strtol("-99999999999", 0, 10) == -2147483647 - 1);

    wchar_t wide[16];
    CHECK(MultiByteToWideChar(65001, 0, "h\xc3\xa9llo", -1, 0, 0) == 6);
    CHECK(MultiByteToWideChar(65001, 0, "h\xc3\xa9llo", -1, wide, 16) == 6 && wcscmp(wide, L"h\u00e9llo") == 0);
}

static int compareInts(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

static void checkMemory(void) {
    char *memory = malloc(100);
    CHECK(memory && (uintptr_t)memory % 16 == 0);
    memset(memory, 7, 100);
    memory = realloc(memory, 5000);
    CHECK(memory[99] == 7);
    free(memory);
    int numbers[50];
    for (int i = 0; i < 50; i++) {
        numbers[i] = (i * 37) % 50;
    }
    qsort(numbers, 50, sizeof(int), compareInts);
    for (int i = 0; i < 50; i++) {
        CHECK(numbers[i] == i);
    }
    char *const pages = VirtualAlloc(0, 0x3000, 0x3000, 4);
    CHECK(pages && (uintptr_t)pages % 0x1000 == 0 && pages[0x2fff] == 0);
    CHECK(VirtualFree(pages, 0, 0x8000));
}

static void checkNumbers(void) {
    CHECK(isNear(pow(2, 10), 1024) && isNear(pow(2, 0.5), 1.41421));
    CHECK(isNear(sinf(1.0f), 0.84147));
    CHECK(isNear(floor(-1.5), -2));
}

/* --- Threads -------------------------------------------------------------------------------------------------- */

static uint64_t section[5];
static int shared;
static HANDLE event;

static uint32_t work(void *data) {
    for (int i = 0; i < 3; i++) {
        EnterCriticalSection(section);
        const int before = shared;
        Sleep(0);
        shared = before + *(int *)data;
        LeaveCriticalSection(section);
    }
    SetEvent(event);
    return 9;
}

static void checkThreads(void) {
    int one = 1;
    int ten = 10;
    uint32_t id = 0;
    InitializeCriticalSection(section);
    event = CreateEventA(0, 1, 0, 0);
    CHECK(WaitForSingleObject(event, 0) == 258);
    HANDLE first = CreateThread(0, 0, work, &one, 0, &id);
    HANDLE second = CreateThread(0, 0, work, &ten, 0, 0);
    CHECK(first && second && id != 0);
    CHECK(WaitForSingleObject(event, 0xffffffff) == 0);
    CHECK(WaitForSingleObject(first, 1000) == 0 && WaitForSingleObject(second, 1000) == 0);
    CHECK(shared == 33);
    CHECK(CloseHandle(first) && CloseHandle(second) && CloseHandle(event));
    const uint64_t before = GetTickCount64();
    Sleep(100);
    CHECK(GetTickCount64() - before >= 90);
}

/* --- Files, settings and libraries --------------------------------------------------------------------------------- */

__declspec(dllexport) int exported(int value) {
    return value * 2;
}

static void checkFiles(void *module) {
    char path[260];
    CHECK(GetModuleFileNameA(module, path, sizeof path) == 18 && strcmp(path, "C:\\GTA6\\engine.dll") == 0);
    CHECK(GetPrivateProfileIntA("Numbers", "speed", 5, "C:\\GTA6\\engine.ini") == 88);
    CHECK(GetPrivateProfileIntA("Numbers", "none", 5, "C:\\GTA6\\engine.ini") == 5);
    CHECK(GetPrivateProfileStringA("names", "Car", "none", path, sizeof path, ".\\engine.ini") == 7);
    CHECK(strcmp(path, "Banshee") == 0);
    CHECK(WritePrivateProfileStringA("Numbers", "speed", "99", "C:\\GTA6\\engine.ini"));
    CHECK(GetPrivateProfileIntA("Numbers", "speed", 5, "C:\\GTA6\\engine.ini") == 99);

    CHECK(fopen("C:\\GTA6\\nothing.txt", "r") == 0);
    void *file = fopen("C:\\GTA6\\notes.txt", "w");
    CHECK(file && fwrite("first\r\nsecond\r\n", 1, 15, file) == 15 && fclose(file) == 0);
    Sleep(200);
    file = fopen("notes.txt", "r");
    CHECK(file && fgets(path, sizeof path, file) && strcmp(path, "first\n") == 0);
    CHECK(fgets(path, sizeof path, file) && strcmp(path, "second\n") == 0 && fgets(path, sizeof path, file) == 0);
    fclose(file);

    int (*const function)(int) = (int (*)(int))GetProcAddress(module, "exported");
    CHECK(function && function(21) == 42);
    CHECK(GetProcAddress(GetModuleHandleA("kernel32.dll"), "Sleep") == (void *)Sleep);
    CHECK(GetProcAddress(GetModuleHandleA("ViceHook.dll"), "somethingNew") == 0 && GetLastError() != 0);
    CHECK(GetModuleHandleA("other.dll") == 0);
}

static const char *const names[] = {"zero", "one"}; /* two addresses that have to be moved */

static uint32_t mainThread(void *module) {
    step(1);
    CHECK(callbacks == 1 && _tls_index == 0);
    CHECK(own == 42);
    own = 43;
    CHECK(own == 43);
    CHECK(strcmp(names[1], "one") == 0);
    SetLastError(1234);
    CHECK(GetLastError() == 1234);
    checkText();
    checkMemory();
    checkNumbers();
    checkThreads();
    checkFiles(module);
    CHECK(unknownFunction(5) == 0);
    step(2);
    while (GetAsyncKeyState(0x76) >= 0) {
        Sleep(0);
    }
    step(3);
    SomethingOfNoUse(); /* which ends it */
    step(4);
    return 0;
}

int DllMain(void *module, uint32_t reason, void *reserved) {
    (void)reserved;
    if (reason == 1) {
        CloseHandle(CreateThread(0, 0, mainThread, module, 0, 0));
    }
    return 1;
}
