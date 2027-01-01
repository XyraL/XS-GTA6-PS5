#include "ol/custom_models.hpp"

#include "core/custom_models.hpp"
#include "core/host.hpp"
#include "core/model_box.hpp"
#include "core/stock_models.hpp"
#include "core/streamer.hpp"
#include "ol/game.hpp"
#include "ol/hash.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

using Act = ModelBox::Act;
using Kind = ModelBox::Kind;
using Problem = ModelBox::Problem;

static_assert(static_cast<int32_t>(CustomModel::Kind::Clothes) == static_cast<int32_t>(Kind::Clothes));

constexpr uint32_t patience = 300;    /* ticks, for a loader that is gone */
constexpr uint32_t betweenTries = 15; /* to put a model in or take it out */
constexpr uint32_t betweenLooks = 30; /* at what is on */
constexpr uint32_t markedFor = 60;    /* before a mark is taken back, when the game still uses its own model */
constexpr uint32_t swapTrial = 90;    /* how long a model that worked before is on trial after it went in */
constexpr uint32_t wholeTrial = 300;  /* how long a new one has to be there once all of its files were */
constexpr uint32_t partTrial = 1800;  /* the same while the game did not need all of them yet */
constexpr uint32_t mostSlowDown = 20; /* times betweenTries */
constexpr uint32_t calmAfterStart = 150;
constexpr uint8_t mostReturns = 3;

constexpr const char *noAnswer = "The loader does not answer. Start the game and the menu again";
constexpr const char *notRemembered = "What is on can not be saved, so nothing is switched on";
constexpr const char *filesChanged = "Its files changed. Switch it on again";
constexpr const char *takenOver = "Another mod loader took its place";
constexpr const char *notForConsole =
    "Its triangles are still those for the PC, which crashes the game. It has to be converted";

ModelBox &box() {
    return host()->shared->models;
}

/* Whether that tick is now or was before. */
bool isReached(uint32_t tick) {
    return static_cast<int32_t>(tickNumber() - tick) >= 0;
}

template <typename... Parts> void say(const Parts &...parts) {
    char line[240];
    TextWriter(line).append("models: ", parts...);
    log(line);
}

/* --- Words -------------------------------------------------------------------------------------------- */

const char *textOf(const ModelBox::Set &set) {
    constexpr const char *missing[] = {
        "The .pft file without _mid or _hi in its name is missing",
        "The _mid.pft file is missing",
        "The _hi.pft file is missing",
    };
    switch (set.problem) {
    case Problem::None:
        return "";
    case Problem::FileMissing:
        return set.kind == Kind::Car ? missing[set.problemFile % ModelBox::filesInSet] : "The .pdr file is missing";
    case Problem::NotReadable:
        return "One of its files can not be read";
    case Problem::NoModel:
        return "One of its files is not a model of this game";
    case Problem::OtherPlatform:
        return "Made for the PC or the Xbox. It has to be converted for the PS5 first";
    case Problem::OtherVersion:
        return "One of its files has another version than the game reads";
    case Problem::Packed:
        return "One of its files is packed. It has to be unpacked first";
    case Problem::WrongSize:
        return "One of its files is not whole. Send it again";
    case Problem::TooLarge:
        return "One of its files is too large: more than 64 MB";
    case Problem::PathTooLong:
        return "The name of the folder or the file is too long";
    case Problem::NameNotPossible:
        return "The name of the file has letters that do not work";
    }
    return "";
}

/* --- What is on --------------------------------------------------------------------------------------- */

struct OwnFile {
    const char *path = nullptr; /* nullptr for none. It stays for good, as the game keeps it */
    streamer::FileHead head;
    uint32_t handle = streamer::none;
    uint32_t index = streamer::none; /* what it takes the place of */
    uint32_t stock = streamer::none; /* the handle of the game's own file there */
};

enum class Step : uint8_t {
    Adding,  /* the game gets to know the files */
    Waiting, /* for the game to let go of its own model */
    On,
    Leaving, /* waits until the game lets go of this one */
};

/* A model that is on, or on its way in or out. */
struct Active {
    Kind kind = Kind::Car;
    Step step = Step::Adding;
    bool isWanted = true;
    bool isProven = false;   /* it was seen before, and the game went on */
    bool isOnTrial = false;  /* if the game closes now, it is off the next time */
    uint8_t returns = 0;     /* how often the game put its own model back */
    uint8_t seenFiles = 0;   /* a bit for each that was in memory */
    uint8_t askedFiles = 0;  /* the same for those that the log has as wanted */
    uint8_t saidFiles = 0;   /* and as there */
    bool isLookedAt = false; /* the loader says that the console can draw it */
    uint32_t misses = 0;     /* how often the game did not let go, in a row */
    uint32_t refusals = 0;   /* how often it could not even be asked to */
    uint32_t id = 0;         /* never the same as that of another one */
    uint32_t list = 0;       /* the one that has to confirm its files first */
    int32_t number = 0;      /* in the list, or -1 */
    char pack[ModelBox::packSize] = {};
    char model[ModelBox::modelSize] = {};
    OwnFile files[ModelBox::filesInSet];
    uint32_t nextTry = 0;
    uint32_t markedAt = 0;
    uint32_t trialEnds = 0;
    uint32_t seenAt = 0;        /* when it showed up, or 0 */
    uint32_t savedAs = 0;       /* the change of the memory that has to be saved first */
    const char *note = nullptr; /* why it goes */
};

Active actives[ModelBox::mostSets];
int32_t activeCount;
uint32_t lastId;
uint32_t lists;

/* --- Notes ---------------------------------------------------------------------------------------------- */

/* Why some of those in the list are off. They go by the name of the set, as each list has other numbers. */
class Notes {
  public:
    void put(const char *pack, const char *model, const char *text) {
        const uint64_t owner = ownerOf(pack, model);
        for (int32_t i = 0; i < count_; i++) {
            if (notes_[i].owner == owner) {
                notes_[i] = notes_[--count_];
                break;
            }
        }
        if (text && count_ < ModelBox::mostSets) {
            notes_[count_++] = {.owner = owner, .text = text};
        }
    }

    /* Or nullptr. */
    [[nodiscard]] const char *find(const ModelBox::Set &set) const {
        const uint64_t owner = ownerOf(set.pack, set.model);
        for (int32_t i = 0; i < count_; i++) {
            if (notes_[i].owner == owner) {
                return notes_[i].text;
            }
        }
        return nullptr;
    }

    void clear() { count_ = 0; }

  private:
    struct Note {
        uint64_t owner;
        const char *text;
    };

    static uint64_t ownerOf(const char *pack, const char *model) {
        constexpr uint64_t factor = 0x9e3779b97f4a7c15;
        return (hashOf(pack) * factor) ^ hashOf(model);
    }

    Note notes_[ModelBox::mostSets] = {};
    int32_t count_ = 0;
};

Notes notes;

int32_t findNumber(const Active &active) {
    for (int32_t i = 0; i < box().count; i++) {
        const ModelBox::Set &set = box().sets[i];
        if (set.kind == active.kind && sameText(set.model, active.model) && sameText(set.pack, active.pack)) {
            return i;
        }
    }
    return -1;
}

Active *findActive(int32_t number) {
    for (int32_t i = 0; i < activeCount; i++) {
        if (actives[i].number == number) {
            return &actives[i];
        }
    }
    return nullptr;
}

bool isSameModel(const Active &a, const Active &b) {
    return a.kind == b.kind && streamer::fileNameOf(a.model).hash == streamer::fileNameOf(b.model).hash;
}

/* The files of a set that changed are not those that the game knows. */
bool hasSameFiles(const Active &active, const ModelBox::Set &set) {
    for (int32_t i = 0; i < ModelBox::filesInSet; i++) {
        const OwnFile &own = active.files[i];
        const ModelBox::File &file = set.files[i];
        if (!sameText(own.path ? own.path : "", file.path) ||
            (own.path && (own.head.size != file.size || own.head.changed != file.changed ||
                          own.head.system != file.system || own.head.graphics != file.graphics))) {
            return false;
        }
    }
    return true;
}

uint64_t sizeOf(const ModelBox::Set &set) {
    uint64_t size = 0;
    for (const ModelBox::File &file : set.files) {
        size += file.path[0] != '\0' ? file.size : 0;
    }
    return size;
}

/* --- Files that the game knows ------------------------------------------------------------------------ */

/* The game keeps what it was told about a file until it closes, and the path too, so these are never given back. */
class KnownFiles {
  public:
    /* The same text at a place where it stays, or nullptr when there is no more room. */
    const char *keep(const char *path) {
        for (int32_t i = 0; i < count_; i++) {
            if (sameText(files_[i].path, path)) {
                return files_[i].path;
            }
        }
        const size_t size = textLength(path) + 1;
        if (count_ == most || used_ + size > sizeof text_) {
            return nullptr;
        }
        char *const kept = text_ + used_;
        __builtin_memcpy(kept, path, size);
        used_ += size;
        files_[count_++] = {.path = kept, .handle = streamer::none};
        return kept;
    }

    /* Tells the game about the file, or about what is different now. Returns its handle, or none. */
    uint32_t add(const OwnFile &file) {
        for (int32_t i = 0; i < count_; i++) {
            File &known = files_[i];
            if (known.path != file.path) {
                continue;
            }
            if (known.handle == streamer::none) {
                known.handle = streamer::addFile(file.path, file.head);
                return known.handle;
            }
            return streamer::changeFile(known.handle, file.path, file.head) ? known.handle : streamer::none;
        }
        return streamer::none;
    }

    void reset() {
        count_ = 0;
        used_ = 0;
    }

  private:
    struct File {
        const char *path;
        uint32_t handle;
    };

    static constexpr int32_t most = ModelBox::mostSets * ModelBox::filesInSet;

    File files_[most] = {};
    char text_[0x20000] = {};
    int32_t count_ = 0;
    size_t used_ = 0;
};

KnownFiles knownFiles;

/* --- The log ------------------------------------------------------------------------------------------- */

/* Writes down what happens next, and gives the loader some time to save it. So when the game crashes, the last line in
 * the log says where. */
class Announcer {
  public:
    /* True once it may happen. Only one at a time: the others have to wait. `step` is a number that only this has. */
    template <typename... Parts> bool isSaid(uint32_t step, const Parts &...parts) {
        if (step_ != 0 && isReached(dueAt_ + tooLate)) { /* it was not done after all */
            step_ = 0;
        }
        if (step_ != 0 && step_ != step) {
            return false;
        }
        if (step_ == 0) {
            step_ = step;
            say(parts...);
            dueAt_ = tickNumber() + (said_ < careful ? longPause : shortPause);
            said_ += said_ < careful ? 1 : 0;
        }
        if (!isReached(dueAt_)) {
            return false;
        }
        step_ = 0;
        return true;
    }

    void reset() {
        step_ = 0;
        said_ = 0;
    }

    /* The numbers of steps: one for the game, then four for each model. */
    static constexpr uint32_t prepare = 1;
    static uint32_t stepOf(const Active &active, int32_t file = ModelBox::filesInSet) {
        constexpr uint32_t each = ModelBox::filesInSet + 1;
        return (active.id * each) + static_cast<uint32_t>(file);
    }

  private:
    static constexpr uint32_t careful = 8;
    static constexpr uint32_t longPause = 5; /* ticks */
    static constexpr uint32_t shortPause = 2;
    static constexpr uint32_t tooLate = 30;

    uint32_t step_ = 0; /* or 0 */
    uint32_t dueAt_ = 0;
    uint32_t said_ = 0;
};

Announcer announcer;

/* --- The memory ----------------------------------------------------------------------------------------- */

/* A file that says what is on, for the next time. The loader writes it, and nothing goes into the game before its name
 * is saved there as one that is new: if the game closes then, it stays off. */
class Memory {
  public:
    /* Returns the number of the change, for isSaved. */
    uint32_t change() { return ++changes_; }

    [[nodiscard]] bool isChanged() const { return changes_ != sent_; }
    [[nodiscard]] bool isSaved(uint32_t change) const { return static_cast<int32_t>(saved_ - change) >= 0; }
    [[nodiscard]] bool hasFailed() const { return hasFailed_; }

    void send() {
        char *const text = reinterpret_cast<char *>(box().room);
        TextWriter out(text, ModelBox::roomSize);
        for (int32_t i = 0; i < activeCount; i++) {
            const Active &active = actives[i];
            if (!active.isWanted) {
                continue;
            }
            uint64_t size = 0;
            for (const OwnFile &file : active.files) {
                size += file.path ? file.head.size : 0;
            }
            out.append(active.isOnTrial ? trialWord : (active.isProven ? provenWord : newWord), ' ');
            out.append(active.kind == Kind::Car ? carWord : clothesWord, ' ', size, ' ', active.model, ' ');
            out.append(active.pack, '\n');
        }
        box().size = static_cast<uint32_t>(out.length());
        sent_ = changes_;
    }

    void answered(bool isDone) {
        hasFailed_ = !isDone;
        saved_ = isDone ? sent_ : saved_;
    }

    void reset() { *this = {}; }

    static constexpr const char *trialWord = "try";
    static constexpr const char *provenWord = "on";
    static constexpr const char *newWord = "new";
    static constexpr const char *carWord = "car";
    static constexpr const char *clothesWord = "clothes";

  private:
    uint32_t changes_ = 0;
    uint32_t sent_ = 0;
    uint32_t saved_ = 0;
    bool hasFailed_ = false;
};

Memory memory;

/* Reads the lines that Memory writes. */
class MemoryReader {
  public:
    explicit MemoryReader(List<const char> text) : text_(text) {}

    /* Goes to the next line. */
    bool next() {
        at_ = end_;
        while (at_ < text_.size() && (text_[at_] == '\n' || text_[at_] == '\r')) {
            at_++;
        }
        end_ = at_;
        while (end_ < text_.size() && text_[end_] != '\n') {
            end_++;
        }
        return at_ < end_;
    }

    template <size_t size> void word(char (&out)[size]) {
        const int32_t start = at_;
        while (at_ < end_ && text_[at_] != ' ') {
            at_++;
        }
        copyText(out, size, text_.begin() + start, static_cast<size_t>(at_ - start));
        at_ += at_ < end_ ? 1 : 0;
    }

    template <size_t size> void rest(char (&out)[size]) {
        copyText(out, size, text_.begin() + at_, static_cast<size_t>(end_ - at_));
        at_ = end_;
    }

  private:
    List<const char> text_;
    int32_t at_ = 0;
    int32_t end_ = 0;
};

/* --- The game ------------------------------------------------------------------------------------------- */

/* How far the game is ready for other files. */
enum class Ready : uint8_t { Untouched, Checked, SeesFiles, Done };

Ready ready;
bool wantsCheck;
bool wantsList;
bool hasStarted;
uint32_t startsAt;
Act inFlight;
uint32_t askedAt;
uint32_t lookedAt; /* the id of the one that the loader looks at */
char report[128];
char lastProblem[sizeof ModelBox::reason]; /* of the whole thing, for the notes about single models */

void tell(const char *text) {
    copyText(report, text);
}

/* Takes it off the list of what is on. Another one gets its place in there. */
void remove(Active &active, const char *note) {
    notes.put(active.pack, active.model, note);
    if (active.number >= 0) {
        box().isUsed[active.number] = 0;
    }
    wantsList = wantsList || note == filesChanged;
    active = actives[--activeCount];
    actives[activeCount] = {};
    memory.change();
}

void refuse(Active &active, const char *why) {
    say(active.model, ": ", why);
    remove(active, why);
}

void giveUp(const char *why) {
    tell(why);
    say(why);
    copyText(lastProblem, why);
    for (int32_t i = activeCount - 1; i >= 0; i--) {
        if (actives[i].step == Step::Adding) {
            remove(actives[i], lastProblem);
        }
    }
}

/* --- One model ------------------------------------------------------------------------------------------- */

void adoptFiles(Active &active, const ModelBox::Set &set) {
    for (int32_t i = 0; i < ModelBox::filesInSet; i++) {
        const ModelBox::File &file = set.files[i];
        if (file.path[0] != '\0') {
            active.files[i] = {.path = knownFiles.keep(file.path),
                               .head = {.flags = file.flags,
                                        .system = file.system,
                                        .graphics = file.graphics,
                                        .size = file.size,
                                        .changed = file.changed}};
        }
    }
}

/* Others for the same model. Calls `visit` until it returns true. */
template <typename Visit> bool visitRivals(const Active &active, Visit visit) {
    for (int32_t i = 0; i < activeCount; i++) {
        if (&actives[i] != &active && isSameModel(actives[i], active) && visit(actives[i])) {
            return true;
        }
    }
    return false;
}

void dismissRivals(const Active &active) {
    visitRivals(active, [](Active &rival) {
        rival.isWanted = false;
        return false;
    });
}

/* Whether any of its files is in the game, or all of them. */
enum class Files : uint8_t { Any, All };
bool isIn(const Active &active, Files files) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const OwnFile &file : active.files) {
        if (!file.path) {
            continue;
        }
        const bool isThere = file.index != streamer::none && streamer::handleOf(file.index) == file.handle;
        if (isThere == (files == Files::Any)) {
            return isThere;
        }
    }
    return files == Files::All;
}

/* Tells the game about one file, and finds out what it can take the place of. Nothing uses it yet. */
const char *addFile(Active &active, int32_t which) {
    OwnFile &file = active.files[which];
    char name[ModelBox::modelSize + 8];
    stockModels::writeName(name, active.kind, active.model, which);
    file.handle = knownFiles.add(file);
    if (file.handle == streamer::none) {
        return "The game has no room for more files";
    }
    if (const char *const wrong = streamer::findPlace(file.handle, stockModels::fileKind(active.kind, which),
                                                      streamer::fileNameOf(name), file.index)) {
        return wrong;
    }
    file.stock = streamer::handleOf(file.index);
    if (streamer::isOutside(file.stock)) {
        return takenOver;
    }
    say(name, ": file ", file.handle, " for place ", file.index, ", which has ", Hex{file.stock});
    return nullptr;
}

/* They may have changed since the list that the user saw. */
bool areFilesConfirmed(const Active &active) {
    return static_cast<int32_t>(lists - active.list) >= 0;
}

void add(Active &active) {
    if (!active.isLookedAt || !areFilesConfirmed(active) ||
        visitRivals(active, [](const Active & /*rival*/) { return true; })) {
        return;
    }
    for (int32_t i = 0; i < ModelBox::filesInSet; i++) {
        OwnFile &file = active.files[i];
        if (!file.path || file.index != streamer::none) {
            continue;
        }
        if (announcer.isSaid(Announcer::stepOf(active, i), "telling the game about ", file.path)) {
            if (const char *const wrong = addFile(active, i)) {
                refuse(active, wrong);
            }
        }
        return;
    }
    active.step = Step::Waiting;
    active.nextTry = tickNumber();
}

/* Whether the game can let go of all that is in these places now. */
bool canLetGo(const Active &active) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const OwnFile &file : active.files) {
        if (file.path &&
            (streamer::isAskedFor(file.index) || (streamer::isLoaded(file.index) && !streamer::canDrop(file.index)))) {
            return false;
        }
    }
    return true;
}

/* Now and then while it waits, for somebody who wonders why nothing happens. */
void sayWhatIsUsed(Active &active) {
    constexpr uint32_t first = 4; /* times betweenTries */
    constexpr uint32_t between = 60;
    if (active.refusals++ % between != first) {
        return;
    }
    for (int32_t i = 0; i < ModelBox::filesInSet; i++) {
        const OwnFile &file = active.files[i];
        if (file.path && (streamer::isAskedFor(file.index) || streamer::isLoaded(file.index))) {
            say(active.model, " waits: the game uses its own file ", i,
                streamer::isAskedFor(file.index) ? ", and loads it" : "",
                streamer::isLoaded(file.index) && !streamer::canDrop(file.index) ? ", and needs it" : "");
        }
    }
}

/* Returns whether none of it is in memory then. If not, the next try takes longer each time. */
bool letGo(Active &active) {
    active.misses += active.misses < mostSlowDown ? 1 : 0;
    active.nextTry = tickNumber() + (active.misses * betweenTries);
    for (const OwnFile &file : active.files) {
        if (file.path && streamer::isLoaded(file.index)) {
            streamer::drop(file.index);
        }
    }
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const OwnFile &file : active.files) {
        if (file.path && (streamer::isLoaded(file.index) || streamer::isAskedFor(file.index))) {
            return false;
        }
    }
    active.misses = 0;
    return true;
}

/* The loader looks after the files of everything that is on or waits. */
bool haveFilesChanged(const Active &active) {
    return active.number >= 0 && box().wasTouched[active.number] != 0;
}

void setTrial(Active &active, bool isOnTrial) {
    active.isOnTrial = isOnTrial;
    active.markedAt = tickNumber();
    active.savedAs = memory.change();
}

/* All files at once, so that the model never changes with the distance. */
void putIn(Active &active) {
    if (!letGo(active)) {
        return;
    }
    /* All of them have to be as they were before the first one changes. */
    for (const OwnFile &file : active.files) {
        if (file.path && streamer::handleOf(file.index) != file.handle &&
            (streamer::handleOf(file.index) != file.stock || !streamer::isUsable(file.index))) {
            active.isWanted = false;
            active.note = takenOver;
            active.step = Step::Leaving;
            return;
        }
    }
    for (const OwnFile &file : active.files) {
        if (file.path) {
            streamer::setHandle(file.index, file.handle);
        }
    }
    say(active.model, " is in");
    active.step = Step::On;
    active.trialEnds = tickNumber() + swapTrial;
    active.seenAt = 0;
}

void waitToPutIn(Active &active) {
    if (!active.isWanted) {
        active.step = Step::Leaving;
        return;
    }
    if (memory.hasFailed() || haveFilesChanged(active)) {
        active.isWanted = false;
        active.note = memory.hasFailed() ? notRemembered : filesChanged;
        return;
    }
    if (!isReached(active.nextTry)) {
        return;
    }
    if (!canLetGo(active)) {
        active.nextTry = tickNumber() + betweenTries;
        sayWhatIsUsed(active);
        if (active.isOnTrial && isReached(active.markedAt + markedFor)) {
            setTrial(active, false);
        }
        return;
    }
    if (!active.isOnTrial) {
        setTrial(active, true);
    }
    if (memory.isSaved(active.savedAs) &&
        announcer.isSaid(Announcer::stepOf(active), "putting ", active.model, " in")) {
        putIn(active);
    }
}

/* Whether the game put its own model back, or somebody else did something. */
void lookAtPlaces(Active &active) {
    bool isLost = false;
    bool isStrange = false;
    for (const OwnFile &file : active.files) {
        if (file.path) {
            const uint32_t now = streamer::handleOf(file.index);
            isLost = isLost || now != file.handle;
            isStrange = isStrange || (now != file.handle && now != file.stock);
        }
    }
    if (isLost && !isStrange && active.returns < mostReturns) {
        active.returns++;
        say("the game put its own ", active.model, " back");
        active.step = Step::Waiting;
        active.nextTry = tickNumber();
    } else if (isLost) {
        active.isWanted = false;
        active.note = takenOver;
    }
}

/* When the game crashes while it loads or draws a new model, the log says which file was the last one. */
void sayOnce(const Active &active, int32_t file, uint8_t &said, const char *what) {
    const auto bit = static_cast<uint8_t>(1U << static_cast<uint32_t>(file));
    if ((said & bit) == 0) {
        said |= bit;
        char name[ModelBox::modelSize + 8];
        stockModels::writeName(name, active.kind, active.model, file);
        say(what, name);
    }
}

/* A model is only known to work once the game had it in memory for a while. */
void watchTrial(Active &active) {
    constexpr uint8_t allFiles = (1U << ModelBox::filesInSet) - 1;
    uint8_t seen = active.seenFiles;
    bool isThere = false;
    for (int32_t i = 0; i < ModelBox::filesInSet; i++) {
        const OwnFile &file = active.files[i];
        const bool isFileThere = file.path && streamer::isLoaded(file.index);
        if (file.path && (isFileThere || streamer::isAskedFor(file.index))) {
            sayOnce(active, i, active.askedFiles, "the game wants ");
        }
        if (isFileThere) {
            sayOnce(active, i, active.saidFiles, "the game has ");
        }
        isThere = isThere || isFileThere;
        seen |= !file.path || isFileThere ? 1U << static_cast<uint32_t>(i) : 0U;
    }
    if (!isThere) {
        active.seenAt = 0;
    } else if (active.seenAt == 0 || seen != active.seenFiles) {
        active.seenAt = tickNumber() | 1U;
    } else if (isReached(active.seenAt + (seen == allFiles ? wholeTrial : partTrial))) {
        say(active.model, " works");
        active.isProven = true;
    }
    active.seenFiles = seen;
}

void watch(Active &active) {
    if (haveFilesChanged(active) && active.isWanted) {
        active.isWanted = false;
        active.note = filesChanged;
    }
    if (!active.isWanted) {
        active.step = Step::Leaving;
        active.nextTry = tickNumber();
        active.savedAs = memory.change();
        return;
    }
    if (!active.isProven) {
        watchTrial(active);
    }
    const bool isOnTrial = !active.isProven || !isReached(active.trialEnds);
    if (isOnTrial != active.isOnTrial) {
        setTrial(active, isOnTrial);
    }
    if (isTick(betweenLooks)) {
        lookAtPlaces(active);
    }
}

void takeOut(Active &active) {
    if (active.isWanted) { /* again */
        active.step = isIn(active, Files::All) ? Step::On : Step::Waiting;
        return;
    }
    if (!isReached(active.nextTry)) {
        return;
    }
    if (!isIn(active, Files::Any)) {
        remove(active, active.note);
        return;
    }
    if (!canLetGo(active)) {
        active.nextTry = tickNumber() + betweenTries;
        return;
    }
    if (!announcer.isSaid(Announcer::stepOf(active), "taking ", active.model, " out") || !letGo(active)) {
        return;
    }
    for (const OwnFile &file : active.files) {
        if (file.path && streamer::handleOf(file.index) == file.handle) {
            streamer::setHandle(file.index, file.stock);
        }
    }
    say(active.model, " is out");
    remove(active, active.note);
}

void workOn(Active &active) {
    switch (active.step) {
    case Step::Adding:
        add(active);
        break;
    case Step::Waiting:
        waitToPutIn(active);
        break;
    case Step::On:
        watch(active);
        break;
    case Step::Leaving:
        takeOut(active);
        break;
    }
}

/* --- The list --------------------------------------------------------------------------------------------- */

/* `list` is the one that has to confirm the files. Returns false when there is no room. */
bool activate(int32_t number, bool isProven, uint32_t list) {
    const ModelBox::Set &set = box().sets[number];
    if (activeCount == ModelBox::mostSets) {
        return false;
    }
    Active &active = actives[activeCount];
    active = {.kind = set.kind, .isProven = isProven, .id = ++lastId, .list = list, .number = number};
    copyText(active.pack, set.pack);
    copyText(active.model, set.model);
    adoptFiles(active, set);
    for (int32_t i = 0; i < ModelBox::filesInSet; i++) {
        if (set.files[i].path[0] != '\0' && !active.files[i].path) {
            active = {};
            notes.put(set.pack, set.model, "Too many files were in use. Start the game again");
            return false;
        }
    }
    dismissRivals(active);
    activeCount++;
    notes.put(set.pack, set.model, nullptr);
    box().isUsed[number] = 1;
    active.savedAs = memory.change();
    return true;
}

/* What was on the last time. Those that were new when the game closed stay off, and so do the game's own files, which
 * are only there for a test. */
void recall(List<const char> text) {
    MemoryReader reader(text);
    int32_t onTrial = 0;
    while (reader.next()) {
        char state[8];
        char kind[8];
        char size[24];
        Active wanted;
        reader.word(state);
        reader.word(kind);
        reader.word(size);
        reader.word(wanted.model);
        reader.rest(wanted.pack);
        wanted.kind = sameText(kind, Memory::carWord) ? Kind::Car : Kind::Clothes;
        const bool isOnTrial = sameText(state, Memory::trialWord);
        onTrial += isOnTrial ? 1 : 0;
        const int32_t number = findNumber(wanted);
        if (number < 0 || box().sets[number].problem != Problem::None) {
            continue;
        }
        int64_t knownSize = 0;
        const bool isSameSize = parseInteger(size, textLength(size), knownSize) &&
                                static_cast<uint64_t>(knownSize) == sizeOf(box().sets[number]);
        if (isOnTrial) {
            notes.put(wanted.pack, wanted.model, "Off, as the game closed while it was new. Switch it on to try again");
        } else if (!sameText(wanted.pack, ModelBox::savedPack) &&
                   (sameText(state, Memory::provenWord) || sameText(state, Memory::newWord))) {
            activate(number, isSameSize && sameText(state, Memory::provenWord), lists);
        }
    }
    if (onTrial > 0) {
        say(onTrial, " were new when the game closed, so they stay off");
        memory.change();
    }
}

void receiveList() {
    const bool isFirst = lists == 0;
    lists++;
    for (int32_t i = activeCount - 1; i >= 0; i--) {
        Active &active = actives[i];
        active.number = findNumber(active);
        const bool isSame = active.number >= 0 && hasSameFiles(active, box().sets[active.number]);
        if (!isSame && active.isWanted) {
            active.isWanted = false;
            active.note = filesChanged;
        }
        if (active.number >= 0) {
            box().isUsed[active.number] = 1;
        }
    }
    if (isFirst && box().size <= ModelBox::roomSize) {
        recall({reinterpret_cast<const char *>(box().room), static_cast<int32_t>(box().size)});
    }
}

/* --- The loader ------------------------------------------------------------------------------------------- */

void ask(Act act) {
    box().act = act;
    __atomic_store_n(&box().asked, box().asked + 1, __ATOMIC_RELEASE);
    inFlight = act;
    askedAt = tickNumber();
}

void receiveCheck(const char *wrong) {
    wantsCheck = false;
    wrong = wrong ? wrong : streamer::look();
    if (!wrong) {
        ready = ready == Ready::Untouched ? Ready::Checked : ready;
        tell("All is as expected: models can be switched on");
        say("all is as expected");
    } else if (ready == Ready::Untouched || ready == Ready::Checked) {
        stockModels::stop(wrong);
        giveUp(wrong);
    } else {
        tell(wrong);
    }
}

/* The one that the loader has to look at next, or nullptr. */
Active *nextToLookAt() {
    for (int32_t i = 0; i < activeCount; i++) {
        Active &active = actives[i];
        if (active.step == Step::Adding && !active.isLookedAt && active.number >= 0 && areFilesConfirmed(active)) {
            return &active;
        }
    }
    return nullptr;
}

void receiveLook(const char *wrong) {
    for (int32_t i = 0; i < activeCount; i++) {
        Active &active = actives[i];
        if (active.id == lookedAt && active.step == Step::Adding) {
            active.isLookedAt = true;
            if (wrong) {
                refuse(active, notForConsole);
            }
            return;
        }
    }
}

/* `wrong` is nullptr when the loader did what it was asked for. */
void receive(Act act, const char *wrong) {
    switch (act) {
    case Act::List:
        if (!wrong) {
            receiveList();
        } else {
            tell(wrong);
            wantsList = true; /* it may still come, and then nobody knows which numbers are in it */
        }
        break;
    case Act::Check:
        receiveCheck(wrong);
        break;
    case Act::Mount:
        if (wrong) {
            giveUp(wrong);
        } else {
            ready = Ready::SeesFiles;
        }
        break;
    case Act::Look:
        receiveLook(wrong);
        break;
    case Act::Remember:
        memory.answered(wrong == nullptr);
        break;
    case Act::Save:
        stockModels::receive(wrong);
        wantsList = wantsList || !stockModels::isBusy(); /* what was saved can be used */
        break;
    case Act::None:
        break;
    }
}

void receiveAnswer() {
    static char reason[sizeof ModelBox::reason];
    const bool isDone = __atomic_load_n(&box().done, __ATOMIC_ACQUIRE) == box().asked;
    if (inFlight == Act::None || (!isDone && !isReached(askedAt + patience))) {
        return;
    }
    const Act act = inFlight;
    inFlight = Act::None; /* before the answer, which may ask for the next one */
    size_t length = 0;
    while (length < sizeof reason - 1 && box().reason[length] != '\0') {
        length++;
    }
    copyText(reason, sizeof reason, box().reason, length);
    if (!isDone) {
        stockModels::stop(noAnswer);
        giveUp(noAnswer);
    }
    const bool isGood = isDone && box().answer == ModelBox::Answer::Done;
    receive(act, isGood ? nullptr : (isDone ? reason : noAnswer));
}

/* Those that the game does not know yet, or -1. */
int32_t firstToAdd() {
    for (int32_t i = 0; i < activeCount; i++) {
        if (actives[i].step == Step::Adding) {
            return i;
        }
    }
    return -1;
}

/* What the loader has to do next, if anything. */
void askNext() {
    const bool isFree = __atomic_load_n(&box().done, __ATOMIC_ACQUIRE) == box().asked;
    if (inFlight != Act::None || !isFree) {
        return;
    }
    const bool hasWork = firstToAdd() >= 0;
    if (memory.isChanged()) {
        memory.send();
        ask(Act::Remember);
    } else if (wantsList) {
        wantsList = false;
        ask(Act::List);
    } else if (wantsCheck || (ready == Ready::Untouched && (hasWork || stockModels::isBusy()))) {
        say("comparing the game with what is known about it");
        ask(Act::Check);
    } else if (hasWork && ready == Ready::Checked) {
        say("the game has to see the files");
        ask(Act::Mount);
    } else if (Active *const active = ready == Ready::SeesFiles || ready == Ready::Done ? nextToLookAt() : nullptr) {
        lookedAt = active->id;
        box().number = active->number;
        ask(Act::Look);
    } else if (stockModels::isBusy() && stockModels::work()) {
        ask(Act::Save);
    }
}

/* Nothing is different in the game until here. */
void prepareGame() {
    const int32_t first = firstToAdd();
    if (first < 0 || !actives[first].isLookedAt ||
        !announcer.isSaid(Announcer::prepare, "the game gets its reading replaced")) {
        return;
    }
    if (const char *const wrong = streamer::replaceReading(actives[first].files[0].path)) {
        giveUp(wrong);
    } else {
        ready = Ready::Done;
        tell("Ready");
    }
}

/* At the start of the game there is enough to do without this. */
bool isStartOver() {
    if (!hasStarted) {
        ModelBox::Startup startup = {};
        __atomic_load(&box().startup, &startup, __ATOMIC_ACQUIRE);
        if (startup == ModelBox::Startup::Unknown) {
            return false;
        }
        hasStarted = true;
        startsAt = tickNumber() + (startup == ModelBox::Startup::Wanted ? calmAfterStart : 0);
        wantsList = wantsList || startup == ModelBox::Startup::Wanted;
    }
    return isReached(startsAt);
}

CustomModel::State stateOf(Step step) {
    switch (step) {
    case Step::Adding:
    case Step::Waiting:
        return CustomModel::State::Waiting;
    case Step::On:
        return CustomModel::State::On;
    case Step::Leaving:
        return CustomModel::State::Leaving;
    }
    return CustomModel::State::Off;
}

const char *textOf(const Active &active) {
    if (active.note) {
        return active.note;
    }
    switch (active.step) {
    case Step::Adding:
        return "Getting ready";
    case Step::Waiting:
        return active.kind == Kind::Car ? "Waits until the game's own one is gone from around you. Go somewhere else"
                                        : "Waits until nobody near you wears the game's own one. Take yours off";
    case Step::On:
        return active.isProven ? "On" : "On, but it was not seen in the game yet";
    case Step::Leaving:
        return "Goes as soon as none of them is around you any more";
    }
    return "";
}

} // namespace

/* --- For the menu ------------------------------------------------------------------------------------------ */

void lookForCustomModels() {
    wantsList = true;
}

uint32_t customModelList() {
    return lists;
}

int32_t customModelCount() {
    return lists != 0 ? box().count : 0;
}

CustomModel customModel(int32_t number) {
    if (number < 0 || number >= customModelCount()) {
        return {};
    }
    const ModelBox::Set &set = box().sets[number];
    CustomModel model = {.kind = static_cast<CustomModel::Kind>(set.kind),
                         .pack = set.pack,
                         .model = set.model,
                         .hash = streamer::fileNameOf(set.model).hash};
    if (const Active *const active = findActive(number)) {
        model.state = active->isWanted ? stateOf(active->step) : CustomModel::State::Leaving;
        model.text = textOf(*active);
    } else if (set.problem != Problem::None) {
        model.state = CustomModel::State::Refused;
        model.text = textOf(set);
    } else if (const char *const note = notes.find(set)) {
        model.text = note;
    }
    return model;
}

bool switchCustomModel(int32_t number, bool isOn) {
    /* While a new list is on its way, the number may stand for another one already. */
    if (number < 0 || number >= customModelCount() || wantsList || inFlight == Act::List) {
        return false;
    }
    Active *const active = findActive(number);
    if (!active) {
        const bool isPossible = box().sets[number].problem == Problem::None;
        wantsList = isOn && isPossible; /* its files may be others by now */
        return !isOn || (isPossible && activate(number, false, lists + 1));
    }
    if (active->isWanted != isOn) {
        active->isWanted = isOn && !active->note; /* with a note it has to go first */
        if (active->isWanted) {
            dismissRivals(*active);
        }
        active->savedAs = memory.change();
    }
    return active->isWanted == isOn;
}

void switchCustomModelsOff() {
    for (int32_t i = 0; i < activeCount; i++) {
        actives[i].isWanted = false;
    }
    if (activeCount > 0) {
        memory.change();
    }
}

void checkForCustomModels() {
    wantsCheck = true;
    wantsList = true;
    tell("Looking at the game");
}

const char *customModelsReport() {
    return report;
}

/* Of the game, even while one of the user's is in its place. */
uint32_t stockHandleOf(uint32_t index) {
    for (int32_t i = 0; i < activeCount; i++) {
        for (const OwnFile &file : actives[i].files) {
            if (file.path && file.index == index && streamer::handleOf(index) == file.handle) {
                return file.stock;
            }
        }
    }
    return streamer::handleOf(index);
}

void updateCustomModels() {
    if (!isStartOver()) {
        return;
    }
    receiveAnswer();
    askNext();
    for (int32_t i = activeCount - 1; i >= 0; i--) { /* one may go, and then the last one is in its place */
        if (actives[i].step == Step::Adding && !actives[i].isWanted) {
            remove(actives[i], actives[i].note);
        } else if (ready == Ready::Done) {
            workOn(actives[i]);
        }
    }
    if (ready == Ready::SeesFiles) {
        prepareGame();
    }
}

void resetCustomModels() {
    for (int32_t i = 0; i < activeCount; i++) {
        actives[i] = {};
    }
    activeCount = 0;
    lastId = 0;
    lists = 0;
    notes.clear();
    knownFiles.reset();
    announcer.reset();
    memory.reset();
    stockModels::reset();
    ready = Ready::Untouched;
    wantsCheck = false;
    wantsList = false;
    hasStarted = false;
    startsAt = 0;
    inFlight = Act::None;
    report[0] = '\0';
}

} // namespace ol
