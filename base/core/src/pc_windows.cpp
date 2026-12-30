#include "core/pc_mods.hpp"
#include "ol/game.hpp"
#include "ol/input.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/menu.hpp"
#include "ol/text.hpp"

/* The functions of Windows for time, memory, libraries, text and the keyboard, as far as mods need them. What asks
 * about the computer gets the answer of a plain one. */

namespace ol {

namespace {

bool keys[pcKeyCount];
bool wasPressed[pcKeyCount]; /* since a mod asked for the last time */

} // namespace

void setPcKey(int32_t key, bool isDown) {
    if (key >= 0 && key < pcKeyCount) {
        wasPressed[key] |= isDown && !keys[key];
        keys[key] = isDown;
    }
}

bool isPcKeyDown(int32_t key) {
    return key >= 0 && key < pcKeyCount && keys[key];
}

PcPad pcPad() {
    struct Button {
        uint32_t ours;
        uint16_t theirs;
    };
    static constexpr Button all[] = {
        {buttons::padUp, 0x1},     {buttons::padDown, 0x2},     {buttons::padLeft, 0x4},  {buttons::padRight, 0x8},
        {buttons::options, 0x10},  {buttons::touchpad, 0x20},   {buttons::l3, 0x40},      {buttons::r3, 0x80},
        {buttons::l1, 0x100},      {buttons::r1, 0x200},        {buttons::cross, 0x1000}, {buttons::circle, 0x2000},
        {buttons::square, 0x4000}, {buttons::triangle, 0x8000},
    };
    constexpr int32_t scale = 256;
    constexpr uint8_t pulled = 255;
    const auto across = [](int8_t value) { return static_cast<int16_t>(value * scale); };
    const auto upwards = [](int8_t value) { return static_cast<int16_t>((-1 - value) * scale); };
    if (isMenuOpen()) {
        return {}; /* the buttons are for the menu now */
    }
    const Input &input = padInput();
    PcPad pad = {.buttons = 0,
                 .leftTrigger = input.isHeld(buttons::l2) ? pulled : uint8_t{0},
                 .rightTrigger = input.isHeld(buttons::r2) ? pulled : uint8_t{0},
                 .sticks = {across(input.leftStick.x), upwards(input.leftStick.y), across(input.rightStick.x),
                            upwards(input.rightStick.y)}};
    for (const Button &button : all) {
        pad.buttons |= input.isHeld(button.ours) ? button.theirs : 0;
    }
    return pad;
}

namespace pc {

namespace {

constexpr int32_t yes = 1;
constexpr int32_t no = 0;

/* For all functions that have nothing to do here. */
uint64_t OL_PC answerNo() {
    return 0;
}

uint64_t OL_PC answerYes() {
    return 1;
}

/* --- Time -------------------------------------------------------------------------------------------- */

constexpr uint64_t perMillisecond = 1000;

uint64_t OL_PC milliseconds() {
    return clockMicroseconds() / perMillisecond;
}

int32_t OL_PC readCounter(uint64_t *out) {
    constexpr uint64_t perMicrosecond = 10;
    *out = clockMicroseconds() * perMicrosecond;
    return yes;
}

int32_t OL_PC readCounterSpeed(uint64_t *out) {
    *out = 10'000'000;
    return yes;
}

int64_t OL_PC cppCounter() {
    return static_cast<int64_t>(clockMicroseconds() * 10);
}

int64_t OL_PC cppCounterSpeed() {
    return 10'000'000;
}

constexpr int64_t someDay = 1'767'000'000;

/* In 100 nanoseconds since 1601. */
void OL_PC readFileTime(uint64_t *out) {
    constexpr uint64_t until1970 = 11'644'473'600;
    constexpr uint64_t inSecond = 10'000'000;
    *out = ((until1970 + uint64_t{someDay}) * inSecond) + (clockMicroseconds() * 10);
}

struct SystemTime {
    uint16_t year;
    uint16_t month;
    uint16_t dayOfWeek;
    uint16_t day;
    uint16_t hour;
    uint16_t minute;
    uint16_t second;
    uint16_t milliseconds;
};

void OL_PC readSystemTime(SystemTime *out) {
    const Date date = dateOf(timeNow());
    *out = {.year = static_cast<uint16_t>(date.year),
            .month = static_cast<uint16_t>(date.month),
            .dayOfWeek = static_cast<uint16_t>(date.dayOfWeek),
            .day = static_cast<uint16_t>(date.day),
            .hour = static_cast<uint16_t>(date.hour),
            .minute = static_cast<uint16_t>(date.minute),
            .second = static_cast<uint16_t>(date.second),
            .milliseconds = static_cast<uint16_t>(milliseconds() % perMillisecond)};
}

/* --- The program -------------------------------------------------------------------------------------- */

void *OL_PC currentProcess() {
    return reinterpret_cast<void *>(-1);
}

uint32_t OL_PC currentProcessId() {
    return 4;
}

void OL_PC endProgram() {
    failPcMod("It ended itself");
}

void OL_PC raiseProblem(uint32_t code) {
    constexpr uint32_t cppProblem = 0xe06d7363;
    char text[96];
    TextWriter(text).append("It ran into a problem that it could not solve (", Hex{code}, ")");
    failPcMod(code == cppProblem ? "It threw a C++ exception, which does not work here" : text);
}

void OL_PC throwProblem() {
    failPcMod("It threw a C++ exception, which does not work here");
}

uint32_t OL_PC lastError() {
    return callingMod().block->lastError;
}

void OL_PC writeLastError(uint32_t error) {
    setLastError(error);
}

const void *OL_PC samePointer(const void *pointer) {
    return pointer;
}

void OL_PC logNarrow(const char *text) {
    logForMod(text);
}

void OL_PC logWide(const Wide *text) {
    char line[200];
    copyNarrow(line, text);
    logNarrow(line);
}

int32_t OL_PC hasProcessorFeature(uint32_t feature) {
    constexpr uint32_t sse = 6;
    constexpr uint32_t sse2 = 10;
    return feature == sse || feature == sse2 ? yes : no;
}

void OL_PC describeSystem(uint32_t *out) {
    constexpr size_t size = 48;
    __builtin_memset(out, 0, size);
    out[0] = 9;          /* a 64-bit processor */
    out[1] = 0x1000;     /* a page */
    out[2] = 0x10000;    /* the lowest address */
    out[4] = 0xffff0000; /* the highest one */
    out[5] = 0x7fff;
    out[6] = 1; /* processors */
    out[8] = 1;
    out[9] = 8664;
    out[10] = 0x10000;
}

void OL_PC describeStart(uint8_t *out) {
    constexpr size_t size = 104;
    __builtin_memset(out, 0, size);
    out[0] = size;
}

/* --- Memory --------------------------------------------------------------------------------------------- */

constexpr uint32_t wantsZeros = 8;

void *OL_PC processHeap() {
    return reinterpret_cast<void *>(0x1000);
}

void *OL_PC allocateOnHeap(void * /*heap*/, uint32_t flags, uint64_t size) {
    return (flags & wantsZeros) != 0 ? allocateEmpty(size) : allocate(size);
}

int32_t OL_PC freeOnHeap(void * /*heap*/, uint32_t /*flags*/, void *memory) {
    release(memory);
    return yes;
}

void *OL_PC resizeOnHeap(void * /*heap*/, uint32_t flags, void *memory, uint64_t size) {
    const size_t before = sizeOf(memory);
    auto *const moved = static_cast<uint8_t *>(resize(memory, size));
    if (moved && size > before && (flags & wantsZeros) != 0) {
        __builtin_memset(moved + before, 0, size - before);
    }
    return moved;
}

uint64_t OL_PC sizeOnHeap(void * /*heap*/, uint32_t /*flags*/, const void *memory) {
    return sizeOf(memory);
}

void *OL_PC allocateLocal(uint32_t flags, uint64_t size) {
    constexpr uint32_t zeros = 0x40;
    return (flags & zeros) != 0 ? allocateEmpty(size) : allocate(size);
}

void *OL_PC freeLocal(void *memory) {
    release(memory);
    return nullptr;
}

constexpr uint32_t runReadWrite = 0x40;

/* Memory that was only set aside before is there already. */
void *OL_PC allocatePages(void *place, uint64_t size, uint32_t /*kind*/, uint32_t /*rights*/) {
    constexpr size_t page = 0x1000;
    if (place) {
        return place;
    }
    void *const memory = allocateAligned(size, page);
    if (memory) {
        __builtin_memset(memory, 0, size);
    }
    return memory;
}

int32_t OL_PC freePages(void *memory, uint64_t /*size*/, uint32_t kind) {
    constexpr uint32_t all = 0x8000;
    if (kind == all) {
        releaseAligned(memory);
    }
    return yes;
}

/* All of a mod can be changed and run anyway. The game around it cannot be reached with this. */
int32_t OL_PC protectPages(const void *memory, uint64_t size, uint32_t /*rights*/, uint32_t *before) {
    const Image &image = callingMod().image;
    const auto *const start = static_cast<const uint8_t *>(memory);
    if (before) {
        *before = runReadWrite;
    }
    const bool isOwn = start >= image.bytes && start + size <= image.bytes + image.size;
    setLastError(isOwn ? 0 : 487);
    return isOwn ? yes : no;
}

struct PageInfo {
    const uint8_t *start;
    const uint8_t *startOfAll;
    uint32_t rightsOfAll;
    uint32_t unknown1;
    uint64_t size;
    uint32_t state;
    uint32_t rights;
    uint32_t kind;
    uint32_t unknown2;
};

uint64_t OL_PC describePages(const uint8_t *place, PageInfo *out, uint64_t size) {
    const Image &image = callingMod().image;
    if (size < sizeof(PageInfo) || place < image.bytes || place >= image.bytes + image.size) {
        return 0;
    }
    *out = {.start = image.bytes,
            .startOfAll = image.bytes,
            .rightsOfAll = runReadWrite,
            .unknown1 = 0,
            .size = image.size,
            .state = 0x1000,
            .rights = runReadWrite,
            .kind = 0x1000000,
            .unknown2 = 0};
    return sizeof(PageInfo);
}

/* --- Libraries ---------------------------------------------------------------------------------------------- */

/* A library is one of the mods, or something that only has a name. That is the start of the memory it runs in, or the
 * address of its name here. */
constexpr const char *libraryNames[] = {"kernel32.dll", "user32.dll", "ntdll.dll", "ucrtbase.dll", "ViceHook.dll"};

void *findLibrary(const char *name) {
    for (int32_t i = 0; i < mostPcMods; i++) {
        const Mod *const mod = findMod(i);
        if (mod && isSameFile(name, mod->file)) {
            return mod->image.bytes;
        }
    }
    switch (kindOfLibrary(name)) {
    case Library::Hook:
        return const_cast<const char **>(&libraryNames[4]);
    case Library::Windows:
        return const_cast<const char **>(&libraryNames[0]);
    default:
        constexpr uint32_t isNotThere = 126;
        setLastError(isNotThere);
        return nullptr;
    }
}

/* The game itself, whose start is of no use to a mod for another one: an empty page. */
void *OL_PC libraryNarrow(const char *name) {
    return name ? findLibrary(name) : callingMod().block->process;
}

void *OL_PC libraryWide(const Wide *name) {
    char narrow[260];
    copyNarrow(narrow, name);
    return name ? findLibrary(narrow) : callingMod().block->process;
}

void *OL_PC loadNarrow(const char *name, void * /*file*/, uint32_t /*flags*/) {
    return libraryNarrow(name);
}

void *OL_PC loadWide(const Wide *name, void * /*file*/, uint32_t /*flags*/) {
    return libraryWide(name);
}

constexpr uint32_t isAddress = 4; /* what is given is no name but something inside */

int32_t OL_PC libraryNarrowEx(uint32_t flags, const char *name, void **out) {
    *out = (flags & isAddress) != 0 ? callingMod().image.bytes : libraryNarrow(name);
    return *out ? yes : no;
}

int32_t OL_PC libraryWideEx(uint32_t flags, const Wide *name, void **out) {
    *out = (flags & isAddress) != 0 ? callingMod().image.bytes : libraryWide(name);
    return *out ? yes : no;
}

const void *OL_PC functionOf(const void *library, const char *name) {
    constexpr uint64_t mostNumber = 0xffff;
    if (reinterpret_cast<uint64_t>(name) <= mostNumber) {
        return nullptr;
    }
    for (int32_t i = 0; i < mostPcMods; i++) {
        const Mod *const mod = findMod(i);
        if (mod && library == mod->image.bytes) {
            return mod->image.exported(name);
        }
    }
    for (const char *const &known : libraryNames) {
        if (library == static_cast<const void *>(&known)) {
            return findFunction(known, name);
        }
    }
    constexpr uint32_t isUnknown = 127;
    setLastError(isUnknown);
    return nullptr;
}

/* The game's folder is where the mods are, as it is on a computer. */
void writePath(const void *library, char (&out)[260]) {
    const char *file = "GTA6.exe";
    for (int32_t i = 0; i < mostPcMods; i++) {
        const Mod *const mod = findMod(i);
        file = mod && library == mod->image.bytes ? mod->file : file;
    }
    TextWriter(out).append("C:\\GTA6\\", file);
}

uint32_t OL_PC pathNarrow(const void *library, char *out, uint32_t size) {
    char path[260];
    writePath(library, path);
    copyText(out, size, path, textLength(path));
    return static_cast<uint32_t>(textLength(path));
}

uint32_t putWide(const char *text, Wide *out, uint32_t size) {
    const size_t length = toWide(text, textLength(text), out, size > 0 ? size - 1 : 0);
    if (size > 0) {
        out[length < size ? length : size - 1] = 0;
    }
    return static_cast<uint32_t>(length);
}

uint32_t OL_PC pathWide(const void *library, Wide *out, uint32_t size) {
    char path[260];
    writePath(library, path);
    return putWide(path, out, size);
}

uint32_t OL_PC folderNarrow(uint32_t size, char *out) {
    copyText(out, size, "C:\\GTA6", 7);
    return 7;
}

uint32_t OL_PC folderWide(uint32_t size, Wide *out) {
    return putWide("C:\\GTA6", out, size);
}

/* --- Text ------------------------------------------------------------------------------------------------------ */

int32_t OL_PC narrowToWide(uint32_t /*page*/, uint32_t /*flags*/, const char *text, int32_t length, Wide *out,
                           int32_t size) {
    const size_t used = length < 0 ? textLength(text) + 1 : static_cast<size_t>(length);
    const auto needed = static_cast<int32_t>(toWide(text, used, out, size > 0 ? static_cast<size_t>(size) : 0));
    return size == 0 || needed <= size ? needed : 0;
}

int32_t OL_PC wideToNarrow(uint32_t /*page*/, uint32_t /*flags*/, const Wide *text, int32_t length, char *out,
                           int32_t size, const char * /*unknown*/, int32_t *wasUnknown) {
    if (wasUnknown) {
        *wasUnknown = no;
    }
    const size_t used = length < 0 ? wideLength(text) + 1 : static_cast<size_t>(length);
    const auto needed = static_cast<int32_t>(toNarrow(text, used, out, size > 0 ? static_cast<size_t>(size) : 0));
    return size == 0 || needed <= size ? needed : 0;
}

uint32_t OL_PC textPage() {
    constexpr uint32_t utf8 = 65001;
    return utf8;
}

int32_t OL_PC describePage(uint32_t /*page*/, uint32_t *out) {
    constexpr size_t size = 20;
    __builtin_memset(out, 0, size);
    out[0] = 1; /* the most bytes of a character: with more the C library would ask for tables of them */
    out[1] = '?';
    return yes;
}

uint16_t kindOf(Wide letter) {
    constexpr uint16_t upper = 1;
    constexpr uint16_t lower = 2;
    constexpr uint16_t digit = 4;
    constexpr uint16_t space = 8;
    constexpr uint16_t punctuation = 0x10;
    constexpr uint16_t control = 0x20;
    constexpr uint16_t blank = 0x40;
    constexpr uint16_t hexadecimal = 0x80;
    constexpr uint16_t any = 0x100;
    const int c = letter < 0x80 ? letter : 0;
    const auto when = [](int is, uint16_t kind) { return static_cast<uint32_t>(is != 0 ? kind : 0); };
    return static_cast<uint16_t>(when(libc::isUpper(c), upper) | when(libc::isLower(c), lower) |
                                 when(libc::isDigit(c), digit) | when(libc::isSpace(c), space) |
                                 when(libc::isPunct(c), punctuation) | when(libc::isControl(c), control) |
                                 when(c == ' ' || c == '\t' ? 1 : 0, blank) | when(libc::isHexDigit(c), hexadecimal) |
                                 when(libc::isLetter(c), any));
}

int32_t OL_PC kindsOfLetters(uint32_t /*what*/, const Wide *text, int32_t length, uint16_t *out) {
    const size_t used = length < 0 ? wideLength(text) + 1 : static_cast<size_t>(length);
    for (size_t i = 0; i < used; i++) {
        out[i] = kindOf(text[i]);
    }
    return yes;
}

int32_t OL_PC mapText(const Wide * /*language*/, uint32_t flags, const Wide *text, int32_t length, Wide *out,
                      int32_t size) {
    constexpr uint32_t toLower = 0x100;
    constexpr uint32_t toUpper = 0x200;
    const auto used = length < 0 ? static_cast<int32_t>(wideLength(text)) + 1 : length;
    for (int32_t i = 0; i < used && i < size; i++) {
        const bool isPlain = text[i] < 0x80;
        const int letter = text[i];
        out[i] = isPlain && (flags & toLower) != 0   ? static_cast<Wide>(libc::toLower(letter))
                 : isPlain && (flags & toUpper) != 0 ? static_cast<Wide>(libc::toUpper(letter))
                                                     : text[i];
    }
    return size == 0 || used <= size ? used : 0;
}

int32_t OL_PC mapTextOld(uint32_t /*language*/, uint32_t flags, const Wide *text, int32_t length, Wide *out,
                         int32_t size) {
    return mapText(nullptr, flags, text, length, out, size);
}

int32_t OL_PC lengthNarrow(const char *text) {
    return text ? static_cast<int32_t>(textLength(text)) : 0;
}

int32_t OL_PC lengthWide(const Wide *text) {
    return text ? static_cast<int32_t>(wideLength(text)) : 0;
}

/* --- The environment -----------------------------------------------------------------------------------------------
 */

const char *OL_PC commandNarrow() {
    return "GTA6.exe";
}

const Wide *OL_PC commandWide() {
    return u"GTA6.exe";
}

const Wide *OL_PC noVariables() {
    static constexpr Wide nothing[2] = {};
    return nothing;
}

/* --- Windows and keys ------------------------------------------------------------------------------------------------
 */

void *OL_PC gameWindow() {
    return reinterpret_cast<void *>(0x10);
}

uint32_t OL_PC processOfWindow(void * /*window*/, uint32_t *process) {
    if (process) {
        *process = currentProcessId();
    }
    return 4;
}

int32_t OL_PC showMessage(void * /*window*/, const char *text, const char * /*title*/, uint32_t /*kind*/) {
    logNarrow(text);
    onGameStack([text] { showHelp(text); });
    return yes;
}

int32_t OL_PC showWideMessage(void * /*window*/, const Wide *text, const Wide * /*title*/, uint32_t /*kind*/) {
    char narrow[256];
    copyNarrow(narrow, text);
    return showMessage(nullptr, narrow, nullptr, 0);
}

uint16_t OL_PC readKeyNow(int32_t key) {
    constexpr uint16_t isDown = 0x8000;
    if (key < 0 || key >= pcKeyCount) {
        return 0;
    }
    const bool wasNew = wasPressed[key];
    wasPressed[key] = false;
    return static_cast<uint16_t>((keys[key] ? isDown : 0) | (wasNew ? 1 : 0));
}

uint16_t OL_PC readKey(int32_t key) {
    constexpr uint16_t isDown = 0x8000;
    return isPcKeyDown(key) ? isDown : 0;
}

int32_t OL_PC readAllKeys(uint8_t *out) {
    for (int32_t i = 0; i < pcKeyCount; i++) {
        out[i] = keys[i] ? 0x80 : 0;
    }
    return yes;
}

int32_t OL_PC readCursor(int32_t *out) {
    out[0] = 0;
    out[1] = 0;
    return yes;
}

/* The size of the screen, as most mods for a PC know it. */
int32_t OL_PC readMetric(int32_t what) {
    constexpr int32_t width = 1920;
    constexpr int32_t height = 1080;
    return what == 0 ? width : (what == 1 ? height : 0);
}

int32_t OL_PC readWindowSize(void * /*window*/, int32_t *out) {
    out[0] = 0;
    out[1] = 0;
    out[2] = readMetric(0);
    out[3] = readMetric(1);
    return yes;
}

struct PadState {
    uint32_t number;
    PcPad pad;
};

uint32_t OL_PC readPad(uint32_t place, PadState *out) {
    constexpr uint32_t isNotThere = 1167;
    static uint32_t number;
    if (place != 0) {
        return isNotThere;
    }
    *out = {.number = ++number, .pad = pcPad()};
    return 0;
}

} // namespace

void setLastError(uint32_t error) {
    callingMod().block->lastError = error;
}

void logForMod(const char *text) {
    char line[200];
    TextWriter(line).append("[mods] ", callingMod().file, ": ", text ? text : "");
    log(line);
}

int64_t timeNow() {
    constexpr uint64_t inSecond = 1'000'000;
    return someDay + static_cast<int64_t>(clockMicroseconds() / inSecond);
}

/* Years start in March here, so that the day of a leap year comes last. */
Date dateOf(int64_t time) {
    constexpr int64_t inMinute = 60;
    constexpr int64_t inHour = 3600;
    constexpr int64_t inDay = 86400;
    constexpr int64_t inEra = 146097; /* days in 400 years */
    constexpr int64_t until1970 = 719468;
    constexpr int32_t cumulative[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    time = time < 0 ? 0 : time;
    const int64_t days = (time / inDay) + until1970;
    const int64_t inThisEra = days % inEra;
    const int64_t year = (inThisEra - (inThisEra / 1460) + (inThisEra / 36524) - (inThisEra / 146096)) / 365;
    const int64_t dayOfYear = inThisEra - ((365 * year) + (year / 4) - (year / 100));
    const int64_t month = ((5 * dayOfYear) + 2) / 153;
    Date date = {.year = static_cast<int32_t>((days / inEra * 400) + year),
                 .month = static_cast<int32_t>(month < 10 ? month + 3 : month - 9),
                 .day = static_cast<int32_t>(dayOfYear - (((153 * month) + 2) / 5) + 1),
                 .hour = static_cast<int32_t>(time % inDay / inHour),
                 .minute = static_cast<int32_t>(time % inHour / inMinute),
                 .second = static_cast<int32_t>(time % inMinute),
                 .dayOfWeek = static_cast<int32_t>(((time / inDay) + 4) % 7),
                 .dayOfYear = 0};
    date.year += date.month <= 2 ? 1 : 0;
    const bool isLeap = date.year % 4 == 0 && (date.year % 100 != 0 || date.year % 400 == 0);
    date.dayOfYear = cumulative[date.month - 1] + date.day - 1 + (isLeap && date.month > 2 ? 1 : 0);
    return date;
}

/* --- Objects ---------------------------------------------------------------------------------------------------------
 */

Object *makeObject(Object::Kind kind) {
    auto *const object = static_cast<Object *>(allocate(sizeof(Object)));
    if (object) {
        *object = {.kind = kind};
    }
    return object;
}

Object *objectOf(void *handle) {
    constexpr uint64_t lowest = 0x10000;
    const auto place = reinterpret_cast<uint64_t>(handle);
    if (place < lowest || place > UINT64_MAX - lowest || place % 16 != 0) {
        return nullptr;
    }
    auto *const object = static_cast<Object *>(handle);
    return object->magic == Object::expectedMagic ? object : nullptr;
}

namespace {

int32_t OL_PC closeObject(void *handle) {
    Object *const object = objectOf(handle);
    if (!object) {
        return yes;
    }
    if (object->kind == Object::Kind::File) {
        closeFile(static_cast<File *>(object->file));
    }
    object->magic = 0;
    release(object);
    return yes;
}

int32_t OL_PC copyHandle(void * /*from*/, void *handle, void * /*to*/, void **out, uint32_t /*access*/,
                         int32_t /*inherits*/, uint32_t /*options*/) {
    *out = handle;
    return yes;
}

} // namespace

namespace {

int32_t OL_PC scale(int32_t number, int32_t times, int32_t over) {
    const int64_t product = int64_t{number} * times;
    const int64_t half = (over < 0 ? -int64_t{over} : int64_t{over}) / 2;
    return over == 0 ? -1 : static_cast<int32_t>((product + (product < 0 ? -half : half)) / over);
}

int32_t OL_PC isUnreadable(const void *memory, uint64_t size) {
    const auto place = reinterpret_cast<uintptr_t>(memory);
    return size == 0 || (memory::isReadable(place, size) && memory::isMapped(place, size)) ? 0 : 1;
}

/* A file is only found by opening it. */
int32_t OL_PC isThere(const void * /*path*/) {
    return 0;
}

} // namespace

List<const PcFunction> windowsFunctions() {
    static const PcFunction all[] = {
        OL_PC_ENTRY("GetTickCount", milliseconds),
        OL_PC_ENTRY("GetTickCount64", milliseconds),
        OL_PC_ENTRY("timeGetTime", milliseconds),
        OL_PC_ENTRY("timeBeginPeriod", answerNo),
        OL_PC_ENTRY("timeEndPeriod", answerNo),
        OL_PC_ENTRY("QueryPerformanceCounter", readCounter),
        OL_PC_ENTRY("QueryPerformanceFrequency", readCounterSpeed),
        OL_PC_ENTRY("_Query_perf_counter", cppCounter),
        OL_PC_ENTRY("_Query_perf_frequency", cppCounterSpeed),
        OL_PC_ENTRY("_Xtime_get_ticks", cppCounter),
        OL_PC_ENTRY("GetSystemTimeAsFileTime", readFileTime),
        OL_PC_ENTRY("GetSystemTimePreciseAsFileTime", readFileTime),
        OL_PC_ENTRY("GetSystemTime", readSystemTime),
        OL_PC_ENTRY("GetLocalTime", readSystemTime),

        OL_PC_ENTRY("GetCurrentProcess", currentProcess),
        OL_PC_ENTRY("GetCurrentProcessId", currentProcessId),
        OL_PC_ENTRY("ExitProcess", endProgram),
        OL_PC_ENTRY("TerminateProcess", endProgram),
        OL_PC_ENTRY("RaiseException", raiseProblem),
        OL_PC_ENTRY("RaiseFailFastException", throwProblem),
        OL_PC_ENTRY("_CxxThrowException", throwProblem),
        OL_PC_ENTRY("RtlUnwindEx", throwProblem),
        OL_PC_ENTRY("RtlUnwind", throwProblem),
        OL_PC_ENTRY("UnhandledExceptionFilter", answerNo),
        OL_PC_ENTRY("SetUnhandledExceptionFilter", answerNo),
        OL_PC_ENTRY("AddVectoredExceptionHandler", answerYes),
        OL_PC_ENTRY("RemoveVectoredExceptionHandler", answerYes),
        OL_PC_ENTRY("SetErrorMode", answerNo),
        OL_PC_ENTRY("RtlCaptureContext", answerNo),
        OL_PC_ENTRY("RtlLookupFunctionEntry", answerNo),
        OL_PC_ENTRY("RtlVirtualUnwind", answerNo),
        OL_PC_ENTRY("RtlPcToFileHeader", answerNo),
        OL_PC_ENTRY("RtlCaptureStackBackTrace", answerNo),
        OL_PC_ENTRY("IsDebuggerPresent", answerNo),
        OL_PC_ENTRY("GetLastError", lastError),
        OL_PC_ENTRY("SetLastError", writeLastError),
        OL_PC_ENTRY("FormatMessageA", answerNo),
        OL_PC_ENTRY("FormatMessageW", answerNo),
        OL_PC_ENTRY("EncodePointer", samePointer),
        OL_PC_ENTRY("DecodePointer", samePointer),
        OL_PC_ENTRY("OutputDebugStringA", logNarrow),
        OL_PC_ENTRY("OutputDebugStringW", logWide),
        OL_PC_ENTRY("IsProcessorFeaturePresent", hasProcessorFeature),
        OL_PC_ENTRY("GetSystemInfo", describeSystem),
        OL_PC_ENTRY("GetNativeSystemInfo", describeSystem),
        OL_PC_ENTRY("GetStartupInfoA", describeStart),
        OL_PC_ENTRY("GetStartupInfoW", describeStart),
        OL_PC_ENTRY("GetCurrentPackageId", answerYes),
        OL_PC_ENTRY("AreFileApisANSI", answerNo),
        OL_PC_ENTRY("CloseHandle", closeObject),
        OL_PC_ENTRY("DuplicateHandle", copyHandle),

        OL_PC_ENTRY("GetProcessHeap", processHeap),
        OL_PC_ENTRY("HeapCreate", processHeap),
        OL_PC_ENTRY("HeapDestroy", answerYes),
        OL_PC_ENTRY("HeapAlloc", allocateOnHeap),
        OL_PC_ENTRY("HeapFree", freeOnHeap),
        OL_PC_ENTRY("HeapReAlloc", resizeOnHeap),
        OL_PC_ENTRY("HeapSize", sizeOnHeap),
        OL_PC_ENTRY("HeapValidate", answerYes),
        OL_PC_ENTRY("HeapSetInformation", answerYes),
        OL_PC_ENTRY("HeapQueryInformation", answerNo),
        OL_PC_ENTRY("LocalAlloc", allocateLocal),
        OL_PC_ENTRY("LocalFree", freeLocal),
        OL_PC_ENTRY("GlobalAlloc", allocateLocal),
        OL_PC_ENTRY("GlobalFree", freeLocal),
        OL_PC_ENTRY("GlobalLock", samePointer),
        OL_PC_ENTRY("GlobalUnlock", answerYes),
        OL_PC_ENTRY("VirtualAlloc", allocatePages),
        OL_PC_ENTRY("VirtualFree", freePages),
        OL_PC_ENTRY("VirtualProtect", protectPages),
        OL_PC_ENTRY("VirtualQuery", describePages),
        OL_PC_ENTRY("FlushInstructionCache", answerYes),

        OL_PC_ENTRY("GetModuleHandleA", libraryNarrow),
        OL_PC_ENTRY("GetModuleHandleW", libraryWide),
        OL_PC_ENTRY("GetModuleHandleExA", libraryNarrowEx),
        OL_PC_ENTRY("GetModuleHandleExW", libraryWideEx),
        OL_PC_ENTRY("LoadLibraryA", libraryNarrow),
        OL_PC_ENTRY("LoadLibraryW", libraryWide),
        OL_PC_ENTRY("LoadLibraryExA", loadNarrow),
        OL_PC_ENTRY("LoadLibraryExW", loadWide),
        OL_PC_ENTRY("FreeLibrary", answerYes),
        OL_PC_ENTRY("GetProcAddress", functionOf),
        OL_PC_ENTRY("GetModuleFileNameA", pathNarrow),
        OL_PC_ENTRY("GetModuleFileNameW", pathWide),
        OL_PC_ENTRY("GetCurrentDirectoryA", folderNarrow),
        OL_PC_ENTRY("GetCurrentDirectoryW", folderWide),

        OL_PC_ENTRY("MultiByteToWideChar", narrowToWide),
        OL_PC_ENTRY("WideCharToMultiByte", wideToNarrow),
        OL_PC_ENTRY("GetACP", textPage),
        OL_PC_ENTRY("GetOEMCP", textPage),
        OL_PC_ENTRY("IsValidCodePage", answerYes),
        OL_PC_ENTRY("IsDBCSLeadByte", answerNo),
        OL_PC_ENTRY("IsDBCSLeadByteEx", answerNo),
        OL_PC_ENTRY("GetCPInfo", describePage),
        OL_PC_ENTRY("GetStringTypeW", kindsOfLetters),
        OL_PC_ENTRY("LCMapStringEx", mapText),
        OL_PC_ENTRY("LCMapStringW", mapTextOld),
        OL_PC_ENTRY("lstrlenA", lengthNarrow),
        OL_PC_ENTRY("MulDiv", scale),
        OL_PC_ENTRY("IsBadReadPtr", isUnreadable),
        OL_PC_ENTRY("PathFileExistsA", isThere),
        OL_PC_ENTRY("PathFileExistsW", isThere),
        OL_PC_ENTRY("lstrlenW", lengthWide),
        OL_PC_ENTRY("GetUserDefaultLCID", answerNo),
        OL_PC_ENTRY("GetLocaleInfoW", answerNo),
        OL_PC_ENTRY("GetLocaleInfoEx", answerNo),
        OL_PC_ENTRY("IsValidLocale", answerNo),
        OL_PC_ENTRY("EnumSystemLocalesW", answerNo),
        OL_PC_ENTRY("GetCommandLineA", commandNarrow),
        OL_PC_ENTRY("GetCommandLineW", commandWide),
        OL_PC_ENTRY("GetEnvironmentStringsW", noVariables),
        OL_PC_ENTRY("FreeEnvironmentStringsW", answerYes),
        OL_PC_ENTRY("GetEnvironmentVariableA", answerNo),
        OL_PC_ENTRY("GetEnvironmentVariableW", answerNo),
        OL_PC_ENTRY("SetEnvironmentVariableA", answerNo),
        OL_PC_ENTRY("SetEnvironmentVariableW", answerNo),

        OL_PC_ENTRY("GetForegroundWindow", gameWindow),
        OL_PC_ENTRY("GetActiveWindow", gameWindow),
        OL_PC_ENTRY("GetFocus", gameWindow),
        OL_PC_ENTRY("FindWindowA", gameWindow),
        OL_PC_ENTRY("FindWindowW", gameWindow),
        OL_PC_ENTRY("GetWindowThreadProcessId", processOfWindow),
        OL_PC_ENTRY("GetClientRect", readWindowSize),
        OL_PC_ENTRY("GetWindowRect", readWindowSize),
        OL_PC_ENTRY("GetSystemMetrics", readMetric),
        OL_PC_ENTRY("MessageBoxA", showMessage),
        OL_PC_ENTRY("MessageBoxW", showWideMessage),
        OL_PC_ENTRY("MessageBeep", answerYes),
        OL_PC_ENTRY("Beep", answerYes),
        OL_PC_ENTRY("PlaySoundA", answerNo),
        OL_PC_ENTRY("PlaySoundW", answerNo),
        OL_PC_ENTRY("GetAsyncKeyState", readKeyNow),
        OL_PC_ENTRY("GetKeyState", readKey),
        OL_PC_ENTRY("GetKeyboardState", readAllKeys),
        OL_PC_ENTRY("MapVirtualKeyA", answerNo),
        OL_PC_ENTRY("MapVirtualKeyW", answerNo),
        OL_PC_ENTRY("SendInput", answerNo),
        OL_PC_ENTRY("keybd_event", answerNo),
        OL_PC_ENTRY("GetCursorPos", readCursor),
        OL_PC_ENTRY("SetCursorPos", answerNo),
        OL_PC_ENTRY("ShowCursor", answerNo),
        OL_PC_ENTRY("XInputGetState", readPad),
        OL_PC_ENTRY("XInputSetState", answerNo),
        OL_PC_ENTRY("XInputEnable", answerNo),
    };
    return all;
}

} // namespace pc

} // namespace ol
