#include "common/real_time.hpp"
#include "pcmods/mod.hpp"
#include "pcmods/pcmods.hpp"

/* The mods in the folder, and those that run. All are off when the game starts, so that one that crashes it cannot do
 * so again and again. */

using namespace ol;

namespace pcMods {

FixedList<File, most> files;
Running running[mostPcMods];
char message[160];

namespace {

int64_t clock;
float clockRest; /* the part of a millisecond that is left over */
RealTime realTime;

FixedList<PcFunction, 128> hook;

/* --- Reading a file --------------------------------------------------------------------------------------- */

constexpr uint32_t mostBytes = 0x1000000;

struct Loading {
    char name[longestFileName + 1] = {}; /* "" while there is nothing to read */
    bool isAsking = false;
    uint8_t *bytes = nullptr;
    uint32_t size = 0;
    uint32_t total = 0;
    const char *problem = nullptr;
};

Loading loading;

File *find(const char *name) {
    for (File &file : files) {
        if (sameText(file.name, name)) {
            return &file;
        }
    }
    return nullptr;
}

void report(File &file, const char *problem) {
    copyText(file.problem, problem);
    file.isOn = false;
    char text[260];
    TextWriter(text).append("~b~", file.label, "~s~: ", problem, ".");
    showHelp(text);
    TextWriter(text).append(file.label, ": ", problem);
    say(text);
    changeList();
}

/* A file may be larger than what fits into one answer. */
void takePart(const FileAnswer &answer) {
    loading.isAsking = false;
    if (answer.result != FileResult::Done || answer.bytes.size() == 0) {
        loading.problem = "The file could not be read";
        return;
    }
    if (answer.total > mostBytes) {
        loading.problem = "The file is larger than 16 MB";
        return;
    }
    if (!loading.bytes) {
        loading.bytes = takePcMemory(answer.total);
        loading.total = answer.total;
    }
    const auto part = static_cast<uint32_t>(answer.bytes.size());
    if (!loading.bytes || answer.total != loading.total || part > loading.total - loading.size) {
        loading.problem = loading.bytes ? "The file changed while it was read" : "There is not enough memory for it";
        return;
    }
    __builtin_memcpy(loading.bytes + loading.size, answer.bytes.begin(), part);
    loading.size += part;
}

void start(File &file) {
    char problem[sizeof file.problem] = {};
    const int32_t mod = startPcMod(file.name, {loading.bytes, static_cast<int32_t>(loading.size)}, problem);
    if (mod == noPcMod) {
        report(file, problem);
        return;
    }
    file.mod = mod;
    file.problem[0] = '\0';
    running[mod] = {.isUsed = true};
    char line[128];
    log(TextWriter(line).append("[mods] ", file.name, " started").text());
    changeList();
}

void updateLoading() {
    if (loading.name[0] == '\0') {
        for (const File &file : files) {
            if (file.isOn && file.mod == noPcMod) {
                copyText(loading.name, file.name);
                break;
            }
        }
    }
    if (loading.name[0] == '\0' || loading.isAsking) {
        return;
    }
    if (!loading.problem && (loading.total == 0 || loading.size < loading.total)) {
        loading.isAsking = readFile(FileFolder::Mods, loading.name, loading.size, takePart);
        return;
    }
    File *const file = find(loading.name);
    if (file && file->isOn && file->mod == noPcMod) {
        if (loading.problem) {
            report(*file, loading.problem);
        } else {
            start(*file);
        }
    }
    freePcMemory(loading.bytes);
    loading = {};
}

/* --- The end of a mod ---------------------------------------------------------------------------------------- */

/* What it made goes away with it. */
void finish(File &file) {
    Running &one = running[file.mod];
    removePages(file.mod);
    stopPcMod(file.mod);
    one.made.removeAll();
    one = {};
    file.mod = noPcMod;
    changeList();
}

/* It may have something to put back, for which it gets a second. */
void stop(File &file) {
    constexpr int64_t patience = 1000;
    Running &one = running[file.mod];
    if (one.isStopping) {
        return;
    }
    one.isStopping = true;
    one.stopAt = clock + patience;
    for (const void *const handler : one.endHandlers) {
        addPcJob(file.mod, {.work =
                                [](const PcJob &job) {
                                    using Handler = void OL_PC();
                                    reinterpret_cast<Handler *>(const_cast<void *>(job.function))();
                                },
                            .function = handler});
    }
    const bool isWaiting = !one.endHandlers.isEmpty() &&
                           addPcJob(file.mod, {.work = [](const PcJob & /*job*/) { caller().isReady = true; }});
    one.isReady = !isWaiting;
}

void updateRunning() {
    for (File &file : files) {
        if (file.mod == noPcMod) {
            continue;
        }
        const Running &one = running[file.mod];
        const char *const problem = problemOfPcMod(file.mod);
        if (*problem != '\0') {
            if (!one.isStopping) {
                report(file, problem);
            }
            finish(file);
        } else if (!file.isOn && !one.isStopping) {
            stop(file);
        }
        if (file.mod != noPcMod && one.isStopping && (one.isReady || clock >= one.stopAt)) {
            finish(file);
        }
    }
}

/* --- The folder ------------------------------------------------------------------------------------------------- */

void takeFiles(List<const ListedFile> listed) {
    constexpr size_t endingLength = 4;
    const auto isThere = [&listed](const File &file) {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const ListedFile &other : listed) {
            if (sameText(other.name, file.name)) {
                return true;
            }
        }
        return false;
    };
    for (int32_t i = files.size() - 1; i >= 0; i--) {
        if (!isThere(files[i]) && files[i].mod == noPcMod) {
            files.remove(i);
        }
    }
    for (const ListedFile &other : listed) {
        const size_t length = textLength(other.name);
        const char *const ending = length > endingLength ? other.name + length - endingLength : "";
        const bool isMod = sameText(ending, ".asi") || sameText(ending, ".dll") || sameText(ending, ".ASI") ||
                           sameText(ending, ".DLL");
        if (isMod && !find(other.name)) {
            File file;
            copyText(file.name, other.name);
            copyText(file.label, sizeof file.label, other.name, length - endingLength);
            files.add(file);
        }
    }
    changeList();
}

/* --- Every frame ----------------------------------------------------------------------------------------------------
 */

void updateClock() {
    constexpr float perSecond = 1000.0F;
    clockRest += realTime.passed() * perSecond;
    const auto whole = static_cast<int64_t>(clockRest);
    clockRest -= static_cast<float>(whole);
    clock += whole;
}

void frame() {
    updateClock();
    updateLoading();
    if (!isAnyOn() && padMode == 0) {
        updateRunning();
        return;
    }
    updateKeys();
    for (int32_t mod = 0; mod < mostPcMods; mod++) {
        if (running[mod].isUsed) {
            updatePages(mod);
        }
    }
    runPcMods(clock);
    updateRunning();
    drawLines();
}

/* What was on when all were stopped. */
FixedList<int32_t, most> stopped;

void init() {
    for (int32_t mod = 0; mod < mostPcMods; mod++) {
        removePages(mod);
        stopPcMod(mod);
        running[mod].made.forgetAll();
        running[mod] = {};
    }
    freePcMemory(loading.bytes);
    loading = {};
    files.clear();
    stopped.clear();
    copyText(message, "");
    releaseKeys();
    clearLines();
    hook.clear();
    const Functions lists[] = {scriptFunctions(), worldFunctions(), screenFunctions(), pageFunctions()};
    for (const Functions &list : lists) {
        for (const PcFunction &function : list) {
            hook.add(function);
        }
    }
    setPcHook(hook);
}

} // namespace

int64_t now() {
    return clock;
}

Running &caller() {
    return running[callingPcMod()];
}

void say(const char *text) {
    copyText(message, text);
    char line[200];
    log(TextWriter(line).append("[mods] ", text).text());
}

void setOn(File &file, bool on) {
    file.isOn = on;
    if (on) {
        file.problem[0] = '\0';
    }
    changeList();
}

void lookForFiles() {
    listFiles(FileFolder::Mods, takeFiles);
}

bool isAnyOn() {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const File &file : files) {
        if (file.isOn || file.mod != noPcMod) {
            return true;
        }
    }
    return false;
}

void stopAll() {
    if (!isAnyOn()) {
        return;
    }
    stopped.clear();
    for (int32_t i = 0; i < files.size(); i++) {
        if (files[i].isOn) {
            stopped.add(i);
            setOn(files[i], false);
        }
    }
    padMode = 0;
}

bool undoStopAll() {
    bool any = false;
    for (const int32_t place : stopped) {
        if (place < files.size() && !files[place].isOn) {
            setOn(files[place], true);
            any = true;
        }
    }
    stopped.clear();
    return any;
}

} // namespace pcMods

const Feature pcModsFeature = {.init = pcMods::init, .frame = pcMods::frame};
