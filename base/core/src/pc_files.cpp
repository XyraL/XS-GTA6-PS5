#include "core/pc_mods.hpp"
#include "ol/files.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"

/* Files for mods. They only get to those next to them, in the folder for mods, and only to settings and notes. Reading
 * and writing them is up to the loader, so a mod waits for some frames. */

namespace ol {

namespace pc {

struct File {
    char name[longestFileName + 1];
    char *text;
    size_t size;
    size_t room;
    size_t place;
    bool canWrite;
    bool isAtEnd;
    bool isChanged;
    bool wentPastEnd;
};

namespace {

constexpr int32_t yes = 1;
constexpr int32_t no = 0;

/* One file is on its way at a time. */
bool isWaiting;
bool isRead;
char *readText;
size_t readSize;
int32_t reader; /* the mod that wants it */

const char *nameIn(const char *path) {
    const char *name = path;
    for (const char *at = path; *at != '\0'; at++) {
        name = *at == '/' || *at == '\\' ? at + 1 : name;
    }
    return name;
}

/* The answer comes while no mod runs. The one that waits for it copies the text, as it is only there for one frame. */
void takeFile(const FileAnswer &answer) {
    isWaiting = false;
    isRead = false;
    if (!findMod(reader) || answer.result != FileResult::Done) {
        return;
    }
    uint8_t *const copy = takePcMemory(static_cast<size_t>(answer.bytes.size()) + 1);
    if (copy) {
        __builtin_memcpy(copy, answer.bytes.begin(), static_cast<size_t>(answer.bytes.size()));
        readText = reinterpret_cast<char *>(copy);
        readSize = static_cast<size_t>(answer.bytes.size());
        isRead = true;
    }
}

/* Waits for a whole text. It belongs to the calling mod, and nullptr means that there is none. */
char *readWhole(const char *name, size_t &size) {
    waitUntil([] { return !isWaiting && !isFileBusy(); });
    reader = callingPcMod();
    isWaiting = readFile(FileFolder::Mods, name, 0, takeFile);
    waitUntil([] { return !isWaiting; });
    if (!isRead) {
        return nullptr;
    }
    isRead = false;
    auto *const text = static_cast<char *>(allocate(readSize + 1));
    if (text) {
        __builtin_memcpy(text, readText, readSize);
        text[readSize] = '\0';
        size = readSize;
    }
    freePcMemory(reinterpret_cast<uint8_t *>(readText));
    return text;
}

bool makeRoom(File &file, size_t size) {
    if (size <= file.room) {
        return true;
    }
    if (size > size_t{mostFileBytes}) {
        return false;
    }
    const size_t room = (size * 2) + 256;
    auto *const text = static_cast<char *>(resize(file.text, room));
    if (!text) {
        return false;
    }
    file.text = text;
    file.room = room;
    return true;
}

} // namespace

File *openFile(const char *path, bool canWrite, bool isNew, bool isAtEnd) {
    const char *const name = nameIn(path);
    if (textLength(name) == 0 || textLength(name) > static_cast<size_t>(longestFileName)) {
        return nullptr;
    }
    auto *const file = static_cast<File *>(allocateEmpty(sizeof(File)));
    if (!file) {
        return nullptr;
    }
    copyText(file->name, name);
    file->canWrite = canWrite;
    file->isAtEnd = isAtEnd;
    if (!isNew) {
        file->text = readWhole(name, file->size);
        file->room = file->text ? file->size : 0;
        if (!file->text && !canWrite) {
            release(file);
            return nullptr;
        }
    }
    file->place = isAtEnd ? file->size : 0;
    file->isChanged = isNew;
    return file;
}

size_t readFrom(File &file, void *out, size_t size) {
    const size_t left = file.place < file.size ? file.size - file.place : 0;
    const size_t used = size < left ? size : left;
    if (used > 0) {
        __builtin_memcpy(out, file.text + file.place, used);
    }
    file.place += used;
    file.wentPastEnd = used < size;
    return used;
}

size_t writeTo(File &file, const void *bytes, size_t size) {
    file.place = file.isAtEnd ? file.size : file.place;
    if (!file.canWrite || !makeRoom(file, file.place + size)) {
        return 0;
    }
    if (file.place > file.size) {
        __builtin_memset(file.text + file.size, 0, file.place - file.size);
    }
    __builtin_memcpy(file.text + file.place, bytes, size);
    file.place += size;
    file.size = file.place > file.size ? file.place : file.size;
    file.isChanged = true;
    return size;
}

bool isAtEnd(const File &file) {
    return file.wentPastEnd;
}

int64_t moveIn(File &file, int64_t distance, int32_t from) {
    const size_t start = from == 0 ? 0 : (from == 1 ? file.place : file.size);
    const int64_t place = static_cast<int64_t>(start) + distance;
    if (place < 0 || place > int64_t{mostFileBytes}) {
        return -1;
    }
    file.place = static_cast<size_t>(place);
    file.wentPastEnd = false;
    return place;
}

int64_t sizeOfFile(const File &file) {
    return static_cast<int64_t>(file.size);
}

void closeFile(File *file) {
    if (!file) {
        return;
    }
    if (file->isChanged && file->canWrite) {
        waitUntil([] { return !isWaiting && !isFileBusy(); });
        writeFile(FileFolder::Mods, file->name, {file->text ? file->text : "", static_cast<int32_t>(file->size)},
                  [](const FileAnswer &answer) {
                      if (answer.result != FileResult::Done) {
                          log("[mods] a file could not be written");
                      }
                  });
    }
    release(file->text);
    release(file);
}

/* --- Settings ------------------------------------------------------------------------------------------- */

namespace {

/* A line of the settings, without the spaces around it. */
struct Line {
    const char *start;
    const char *end;
    const char *next;
};

bool isSpace(char letter) {
    return letter == ' ' || letter == '\t' || letter == '\r';
}

Line readLine(const char *at, const char *end) {
    Line line = {.start = at, .end = at, .next = end};
    while (line.end < end && *line.end != '\n') {
        line.end++;
    }
    line.next = line.end < end ? line.end + 1 : end;
    while (line.start < line.end && isSpace(*line.start)) {
        line.start++;
    }
    while (line.end > line.start && isSpace(line.end[-1])) {
        line.end--;
    }
    return line;
}

bool isName(const char *start, const char *end, const char *name) {
    while (end > start && isSpace(end[-1])) {
        end--;
    }
    const auto length = static_cast<size_t>(end - start);
    return length == textLength(name) && compareLetters(start, name, length) == 0;
}

/* Where a setting is in the text. */
struct Place {
    Line line = {};
    const char *value = nullptr;      /* nullptr when it is not there */
    const char *sectionEnd = nullptr; /* after the last line of its section, or nullptr when that is not there */
};

Place findPlace(const char *text, size_t size, const char *section, const char *key) {
    Place place;
    bool isInside = *section == '\0';
    place.sectionEnd = isInside ? text : nullptr;
    const char *const end = text + size;
    for (const char *at = text; at < end;) {
        const Line line = readLine(at, end);
        at = line.next;
        if (line.start == line.end || *line.start == ';' || *line.start == '#') {
            continue;
        }
        if (*line.start == '[') {
            isInside = line.end[-1] == ']' && isName(line.start + 1, line.end - 1, section);
            place.sectionEnd = isInside ? line.next : place.sectionEnd;
            continue;
        }
        if (!isInside) {
            continue;
        }
        place.sectionEnd = line.next;
        const char *middle = line.start;
        while (middle < line.end && *middle != '=') {
            middle++;
        }
        if (middle < line.end && isName(line.start, middle, key)) {
            place.line = line;
            place.value = middle + 1;
            return place;
        }
    }
    return place;
}

const char *settingIn(const char *text, size_t size, const char *section, const char *key) {
    static char value[512];
    const Place place = findPlace(text, size, section ? section : "", key);
    if (!place.value) {
        return nullptr;
    }
    const char *start = place.value;
    const char *end = place.line.end;
    for (const char *at = start; at + 1 < end; at++) { /* a comment starts after a space */
        if (isSpace(*at) && at[1] == ';') {
            end = at;
        }
    }
    while (start < end && isSpace(*start)) {
        start++;
    }
    while (end > start && isSpace(end[-1])) {
        end--;
    }
    if (end - start >= 2 && *start == '"' && end[-1] == '"') {
        start++;
        end--;
    }
    copyText(value, sizeof value, start, static_cast<size_t>(end - start));
    return value;
}

/* A new text for the settings, with one of them changed. */
bool changeSetting(Settings &settings, const char *section, const char *key, const char *value) {
    const char *const text = settings.text ? settings.text : "";
    const char *const end = text + settings.size;
    const Place place = findPlace(text, settings.size, section, key);
    char line[640];
    TextWriter out(line);
    const char *from = end; /* what is left out, and replaced with the line */
    const char *to = end;
    if (place.value) {
        from = place.line.start;
        to = place.line.next;
    } else if (place.sectionEnd) {
        from = place.sectionEnd;
        to = place.sectionEnd;
        if (from > text && from[-1] != '\n') {
            out.append("\r\n");
        }
    } else {
        out.append(settings.size > 0 ? "\r\n" : "", '[', section, "]\r\n");
    }
    if (value) {
        out.append(key, '=', value, "\r\n");
    }
    const auto before = static_cast<size_t>(from - text);
    const auto after = static_cast<size_t>(end - to);
    auto *const changed = static_cast<char *>(allocate(before + out.length() + after + 1));
    if (out.isFull() || !changed) {
        return false;
    }
    __builtin_memcpy(changed, text, before);
    __builtin_memcpy(changed + before, line, out.length());
    __builtin_memcpy(changed + before + out.length(), to, after);
    release(settings.text);
    settings.text = changed;
    settings.size = before + out.length() + after;
    settings.text[settings.size] = '\0';
    settings.isChanged = true;
    return true;
}

/* name.ini for name.asi */
void writeSettingsName(const Mod &mod, char (&out)[longestFileName + 1]) {
    constexpr size_t endingLength = 4;
    const size_t length = textLength(mod.file);
    copyText(out, sizeof out, mod.file, length > endingLength ? length - endingLength : length);
    TextWriter(out + textLength(out), sizeof out - textLength(out)).append(".ini");
}

bool isOwnSettings(const char *path) {
    char name[longestFileName + 1] = {};
    writeSettingsName(callingMod(), name);
    return isSameFile(path, name);
}

} // namespace

void loadSettings() {
    char name[longestFileName + 1] = {};
    Mod &mod = callingMod();
    writeSettingsName(mod, name);
    mod.settings.text = readWhole(name, mod.settings.size);
}

void saveSettings(Mod &mod) {
    if (!mod.settings.isChanged || isWaiting || isFileBusy()) {
        return;
    }
    char name[longestFileName + 1] = {};
    writeSettingsName(mod, name);
    mod.settings.isChanged =
        !writeFile(FileFolder::Mods, name, {mod.settings.text, static_cast<int32_t>(mod.settings.size)},
                   [](const FileAnswer & /*answer*/) {});
}

namespace {

/* The functions of Windows for such files. Any other file than the mod's own is read again each time. */
const char *OL_PC findSettingIn(const char *path, const char *section, const char *key) {
    static char value[512];
    if (!section || !key) {
        return nullptr;
    }
    if (!path || isOwnSettings(path)) {
        const Settings &own = callingMod().settings;
        return own.text ? settingIn(own.text, own.size, section, key) : nullptr;
    }
    size_t size = 0;
    char *const text = readWhole(nameIn(path), size);
    if (!text) {
        return nullptr;
    }
    const char *const found = settingIn(text, size, section, key);
    if (found) {
        copyText(value, found);
    }
    release(text);
    return found ? value : nullptr;
}

uint32_t OL_PC settingText(const char *section, const char *key, const char *otherwise, char *out, uint32_t size,
                           const char *path) {
    const char *const found = findSettingIn(path, section, key);
    const char *const text = found ? found : (otherwise ? otherwise : "");
    copyText(out, size, text, textLength(text));
    return static_cast<uint32_t>(textLength(out));
}

int32_t numberOf(const char *text, int32_t otherwise) {
    int64_t number = 0;
    size_t length = 0;
    while (text[length] == '-' || text[length] == '+' || libc::isDigit(text[length]) != 0) {
        length++;
    }
    return parseInteger(text, length, number) ? static_cast<int32_t>(number) : otherwise;
}

int32_t OL_PC settingNumber(const char *section, const char *key, int32_t otherwise, const char *path) {
    const char *const found = findSettingIn(path, section, key);
    return found ? numberOf(found, 0) : otherwise;
}

int32_t OL_PC writeSetting(const char *section, const char *key, const char *value, const char *path) {
    if (!section || !key || !isOwnSettings(path)) {
        return no;
    }
    return changeSetting(callingMod().settings, section, key, value) ? yes : no;
}

struct NarrowNames {
    char section[128];
    char key[128];
    char path[260];

    NarrowNames(const Wide *wideSection, const Wide *wideKey, const Wide *widePath) {
        copyNarrow(section, wideSection);
        copyNarrow(key, wideKey);
        copyNarrow(path, widePath);
    }
};

uint32_t OL_PC settingWide(const Wide *section, const Wide *key, const Wide *otherwise, Wide *out, uint32_t size,
                           const Wide *path) {
    const NarrowNames names(section, key, path);
    char standard[512];
    copyNarrow(standard, otherwise);
    const char *const found = findSettingIn(names.path, names.section, names.key);
    const char *const text = found ? found : standard;
    if (size == 0) {
        return 0;
    }
    const size_t length = toWide(text, textLength(text), out, size - 1);
    const size_t used = length < size ? length : size - 1;
    out[used] = 0;
    return static_cast<uint32_t>(used);
}

int32_t OL_PC settingNumberWide(const Wide *section, const Wide *key, int32_t otherwise, const Wide *path) {
    const NarrowNames names(section, key, path);
    return settingNumber(names.section, names.key, otherwise, names.path);
}

int32_t OL_PC writeSettingWide(const Wide *section, const Wide *key, const Wide *value, const Wide *path) {
    const NarrowNames names(section, key, path);
    char narrow[512];
    copyNarrow(narrow, value);
    return writeSetting(names.section, names.key, value ? narrow : nullptr, names.path);
}

/* --- Files by handles -------------------------------------------------------------------------------------- */

void *invalid() {
    return reinterpret_cast<void *>(-1);
}

File *fileOf(void *handle) {
    const Object *const object = objectOf(handle);
    return object && object->kind == Object::Kind::File ? static_cast<File *>(object->file) : nullptr;
}

void *OL_PC openNarrow(const char *path, uint32_t access, uint32_t /*sharing*/, void * /*security*/, uint32_t how) {
    constexpr uint32_t writes = 0x40000000;
    constexpr uint32_t adds = 0x4;
    constexpr uint32_t createNew = 1;
    constexpr uint32_t createAlways = 2;
    constexpr uint32_t isNotThere = 2;
    constexpr uint32_t replace = 5;
    const bool canWrite = (access & (writes | adds)) != 0;
    const bool isNew = how == createNew || how == createAlways || how == replace;
    File *const file = openFile(path, canWrite, isNew, (access & writes) == 0 && canWrite);
    Object *const object = file ? makeObject(Object::Kind::File) : nullptr;
    if (!object) {
        setLastError(isNotThere);
        return invalid();
    }
    setLastError(0);
    object->file = file;
    return object;
}

void *OL_PC openWide(const Wide *path, uint32_t access, uint32_t sharing, void *security, uint32_t how) {
    char narrow[260];
    copyNarrow(narrow, path);
    return openNarrow(narrow, access, sharing, security, how);
}

int32_t OL_PC readHandle(void *handle, void *out, uint32_t size, uint32_t *done) {
    File *const file = fileOf(handle);
    const auto used = file ? static_cast<uint32_t>(readFrom(*file, out, size)) : 0;
    if (done) {
        *done = used;
    }
    return file ? yes : no;
}

int32_t OL_PC writeHandle(void *handle, const void *bytes, uint32_t size, uint32_t *done) {
    File *const file = fileOf(handle);
    const auto used = file ? static_cast<uint32_t>(writeTo(*file, bytes, size)) : 0;
    if (done) {
        *done = used;
    }
    return file && used == size ? yes : no;
}

int32_t OL_PC moveHandle(void *handle, int64_t distance, int64_t *place, uint32_t from) {
    File *const file = fileOf(handle);
    const int64_t moved = file ? moveIn(*file, distance, static_cast<int32_t>(from)) : -1;
    if (place) {
        *place = moved;
    }
    return moved >= 0 ? yes : no;
}

uint32_t OL_PC moveHandleOld(void *handle, int32_t distance, int32_t * /*high*/, uint32_t from) {
    File *const file = fileOf(handle);
    return static_cast<uint32_t>(file ? moveIn(*file, distance, static_cast<int32_t>(from)) : -1);
}

uint32_t OL_PC sizeOfHandle(void *handle, uint32_t *high) {
    const File *const file = fileOf(handle);
    if (high) {
        *high = 0;
    }
    return static_cast<uint32_t>(file ? sizeOfFile(*file) : -1);
}

int32_t OL_PC sizeOfHandleEx(void *handle, int64_t *size) {
    const File *const file = fileOf(handle);
    *size = file ? sizeOfFile(*file) : 0;
    return file ? yes : no;
}

uint32_t OL_PC kindOfHandle(void *handle) {
    return fileOf(handle) ? 1 : 0;
}

uint64_t OL_PC notHere() {
    constexpr uint32_t isNotThere = 2;
    setLastError(isNotThere);
    return 0;
}

uint64_t OL_PC notFound() {
    constexpr uint32_t isNotThere = 2;
    setLastError(isNotThere);
    return UINT64_MAX;
}

uint64_t OL_PC nothing() {
    return 0;
}

uint64_t OL_PC done() {
    return 1;
}

} // namespace

List<const PcFunction> fileFunctions() {
    static const PcFunction all[] = {
        OL_PC_ENTRY("GetPrivateProfileStringA", settingText),
        OL_PC_ENTRY("GetPrivateProfileStringW", settingWide),
        OL_PC_ENTRY("GetPrivateProfileIntA", settingNumber),
        OL_PC_ENTRY("GetPrivateProfileIntW", settingNumberWide),
        OL_PC_ENTRY("WritePrivateProfileStringA", writeSetting),
        OL_PC_ENTRY("WritePrivateProfileStringW", writeSettingWide),
        OL_PC_ENTRY("CreateFileA", openNarrow),
        OL_PC_ENTRY("CreateFileW", openWide),
        OL_PC_ENTRY("ReadFile", readHandle),
        OL_PC_ENTRY("WriteFile", writeHandle),
        OL_PC_ENTRY("SetFilePointer", moveHandleOld),
        OL_PC_ENTRY("SetFilePointerEx", moveHandle),
        OL_PC_ENTRY("GetFileSize", sizeOfHandle),
        OL_PC_ENTRY("GetFileSizeEx", sizeOfHandleEx),
        OL_PC_ENTRY("GetFileType", kindOfHandle),
        OL_PC_ENTRY("SetEndOfFile", done),
        OL_PC_ENTRY("FlushFileBuffers", done),
        OL_PC_ENTRY("DeleteFileA", notHere),
        OL_PC_ENTRY("DeleteFileW", notHere),
        OL_PC_ENTRY("MoveFileExW", notHere),
        OL_PC_ENTRY("CreateDirectoryA", done),
        OL_PC_ENTRY("CreateDirectoryW", done),
        OL_PC_ENTRY("GetFileAttributesA", notFound),
        OL_PC_ENTRY("GetFileAttributesW", notFound),
        OL_PC_ENTRY("GetFileAttributesExW", notHere),
        OL_PC_ENTRY("GetFileInformationByHandle", notHere),
        OL_PC_ENTRY("FindFirstFileA", notFound),
        OL_PC_ENTRY("FindFirstFileW", notFound),
        OL_PC_ENTRY("FindFirstFileExW", notFound),
        OL_PC_ENTRY("FindNextFileA", notHere),
        OL_PC_ENTRY("FindNextFileW", notHere),
        OL_PC_ENTRY("FindClose", done),
        OL_PC_ENTRY("GetStdHandle", nothing),
        OL_PC_ENTRY("SetStdHandle", done),
        OL_PC_ENTRY("AllocConsole", nothing),
        OL_PC_ENTRY("GetConsoleWindow", nothing),
        OL_PC_ENTRY("FreeConsole", nothing),
        OL_PC_ENTRY("AttachConsole", nothing),
        OL_PC_ENTRY("SetConsoleTitleA", nothing),
        OL_PC_ENTRY("SetConsoleTitleW", nothing),
        OL_PC_ENTRY("GetConsoleMode", nothing),
        OL_PC_ENTRY("SetConsoleMode", nothing),
        OL_PC_ENTRY("GetConsoleCP", nothing),
        OL_PC_ENTRY("GetConsoleOutputCP", nothing),
        OL_PC_ENTRY("WriteConsoleA", nothing),
        OL_PC_ENTRY("WriteConsoleW", nothing),
        OL_PC_ENTRY("ReadConsoleW", nothing),
    };
    return all;
}

} // namespace pc

const char *findPcSetting(int32_t mod, const char *section, const char *key) {
    const pc::Mod *const found = pc::findMod(mod);
    return found && found->settings.text ? pc::settingIn(found->settings.text, found->settings.size, section, key)
                                         : nullptr;
}

bool setPcSetting(int32_t mod, const char *section, const char *key, const char *value) {
    return callingPcMod() == mod && pc::changeSetting(pc::callingMod().settings, section ? section : "", key, value);
}

} // namespace ol
