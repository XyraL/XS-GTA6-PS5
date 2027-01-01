#include "ol_loader/model_folder.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <tuple>
#include <utility>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/model_checks.hpp"
#include "ol_loader/model_mesh.hpp"

namespace ol::loader {

namespace {

using Kind = ModelBox::Kind;
using Problem = ModelBox::Problem;
using Set = ModelBox::Set;

struct CloseFile {
    void operator()(FILE *file) const { std::fclose(file); }
};
using OpenFile = std::unique_ptr<FILE, CloseFile>;

/* How the files of a model are called, in the order of Set::files. */
struct Ending {
    Kind kind;
    int32_t file;
    const char *text;
};

constexpr Ending endings[] = {
    {.kind = Kind::Car, .file = 1, .text = "_mid.pft"}, {.kind = Kind::Car, .file = 2, .text = "_hi.pft"},
    {.kind = Kind::Car, .file = 0, .text = ".pft"},     {.kind = Kind::Clothes, .file = 1, .text = "+hi.pdd"},
    {.kind = Kind::Clothes, .file = 0, .text = ".pdr"},
};

/* The same kinds of files, but for the Xbox and the PC or for the game before. */
constexpr Ending otherEndings[] = {
    {.kind = Kind::Car, .file = 1, .text = "_mid.zft"}, {.kind = Kind::Car, .file = 2, .text = "_hi.zft"},
    {.kind = Kind::Car, .file = 0, .text = ".zft"},     {.kind = Kind::Car, .file = 2, .text = "_hi.yft"},
    {.kind = Kind::Car, .file = 0, .text = ".yft"},     {.kind = Kind::Clothes, .file = 1, .text = "+hi.zdd"},
    {.kind = Kind::Clothes, .file = 0, .text = ".zdr"}, {.kind = Kind::Clothes, .file = 0, .text = ".ydd"},
};

/* These have to be there. A piece of clothing may come without the one for close up. */
constexpr int32_t neededFiles(Kind kind) {
    return kind == Kind::Car ? ModelBox::filesInSet : 1;
}

/* A resource for this console that is not packed, in the versions that the game reads. 0 for one that is not known. */
struct Format {
    Kind kind;
    int32_t file;
    uint32_t version;
};

constexpr Format formats[] = {
    {.kind = Kind::Car, .file = 0, .version = 0x62},  {.kind = Kind::Car, .file = 1, .version = 0x62},
    {.kind = Kind::Car, .file = 2, .version = 0x62},  {.kind = Kind::Clothes, .file = 0, .version = 177},
    {.kind = Kind::Clothes, .file = 1, .version = 0},
};

std::string lowerCase(std::string_view text) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(),
                           [](char letter) { return static_cast<char>(std::tolower(static_cast<uint8_t>(letter))); });
    return lower;
}

bool isModelName(std::string_view name) {
    return !name.empty() && name.size() < size_t{ModelBox::modelSize} && std::ranges::all_of(name, [](char letter) {
        return std::isalnum(static_cast<uint8_t>(letter)) != 0 || letter == '_' || letter == '-' || letter == '+';
    });
}

bool isPlainText(std::string_view text) {
    return std::ranges::none_of(text, [](char letter) { return static_cast<uint8_t>(letter) < ' '; });
}

/* The names of what is in a folder, without what is hidden. */
std::vector<std::string> namesIn(const std::string &folder) {
    std::vector<std::string> names;
    if (DIR *const directory = opendir(folder.c_str())) {
        while (const dirent *const entry = readdir(directory)) {
            if (const std::string name = entry->d_name; !name.starts_with('.') && isPlainText(name)) {
                names.push_back(name);
            }
        }
        closedir(directory);
    }
    std::ranges::sort(names);
    return names;
}

template <size_t size> void put(char (&out)[size], const std::string &text) {
    const size_t length = std::min(text.size(), size - 1);
    std::copy_n(text.begin(), length, out);
    out[length] = '\0';
}

using Sets = std::map<std::tuple<std::string, std::string>, Set>;

void addProblem(Set &set, Problem problem, int32_t file) {
    if (set.problem == Problem::None && problem != Problem::None) {
        set.problem = problem;
        set.problemFile = static_cast<uint8_t>(file);
    }
}

void addFile(Sets &sets, Kind kind, const std::string &folder, const std::string &pack, const std::string &name) {
    const std::optional<ModelFileName> found = modelFileOf(kind, name);
    if (!found) {
        return;
    }
    Set &set = sets[{pack, found->model}];
    set.kind = kind;
    put(set.pack, pack);
    put(set.model, found->model);
    const std::string path = (pack.empty() ? folder : folder + "/" + pack) + "/" + name;
    if (path.size() > size_t{ModelBox::longestPath} || pack.size() >= size_t{ModelBox::packSize}) {
        addProblem(set, Problem::PathTooLong, found->file);
    } else if (!isModelName(found->model)) {
        addProblem(set, Problem::NameNotPossible, found->file);
    } else if (found->isForOthers) {
        addProblem(set, Problem::OtherPlatform, found->file);
    } else {
        ModelBox::File &file = set.files[found->file];
        put(file.path, path);
        addProblem(set, lookAtModel(file, kind, found->file), found->file);
    }
}

bool isFolder(const std::string &path) {
    struct stat details = {};
    return stat(path.c_str(), &details) == 0 && S_ISDIR(details.st_mode);
}

bool isSameFile(const ModelBox::File &file) {
    struct stat details = {};
    return stat(file.path, &details) == 0 && S_ISREG(details.st_mode) &&
           static_cast<uint64_t>(details.st_size) == file.size && int64_t{details.st_mtime} == file.changed;
}

/* So that it is still there when the whole console goes down a moment later. */
bool replaceSafely(const std::string &path, std::string_view text) {
    const std::string next = path + ".new";
    OpenFile file(std::fopen(next.c_str(), "wb"));
    if (!file) {
        return false;
    }
    const bool isWritten = std::fwrite(text.data(), 1, text.size(), file.get()) == text.size() &&
                           std::fflush(file.get()) == 0 && fsync(fileno(file.get())) == 0;
    return std::fclose(file.release()) == 0 && isWritten && std::rename(next.c_str(), path.c_str()) == 0;
}

bool isNameToSave(std::string_view name) {
    constexpr std::array<std::string_view, 3> saved = {".pft", ".pdr", ".pdd"};
    return std::ranges::any_of(saved, [name](std::string_view ending) {
        return name.ends_with(ending) && isModelName(name.substr(0, name.size() - ending.size()));
    });
}

/* Files of the game itself, which can go back into it to see that all of this works. */
std::vector<Set> savedIn(const std::string &folder, Kind kind) {
    std::vector<Set> sets = modelsIn(folder, kind);
    for (Set &set : sets) {
        put(set.pack, ModelBox::savedPack);
    }
    return sets;
}

bool hasUsable(const std::string &folder, Kind kind) {
    return std::ranges::any_of(modelsIn(folder, kind), [](const Set &set) { return set.problem == Problem::None; });
}

} // namespace

std::optional<ModelFileName> modelFileOf(ModelBox::Kind kind, std::string_view name) {
    const std::string lower = lowerCase(name);
    const auto find = [&](std::span<const Ending> list, bool isForOthers) -> std::optional<ModelFileName> {
        for (const Ending &ending : list) {
            const size_t length = std::strlen(ending.text);
            if (ending.kind == kind && lower.size() > length && lower.ends_with(ending.text)) {
                return ModelFileName{
                    .model = lower.substr(0, lower.size() - length), .file = ending.file, .isForOthers = isForOthers};
            }
        }
        return std::nullopt;
    };
    std::optional<ModelFileName> found = find(endings, false);
    return found ? found : find(otherEndings, true);
}

ModelBox::Problem lookAtModel(ModelBox::File &file, ModelBox::Kind kind, int32_t index) {
    constexpr uint32_t magic = 0x38435352; /* RSC8 */
    constexpr uint32_t notPacked = 0x1f00;
    constexpr uint64_t headSize = 16;
    constexpr uint64_t largest = 64ULL << 20U;
    constexpr uint64_t systemPlace = 5; /* the first digit of an address in the first part */
    struct Head {
        uint32_t magic;
        uint32_t flags;
        uint32_t system;
        uint32_t graphics;
        uint64_t first[2]; /* of what follows. The second one is an address in it */
    };
    struct stat details = {};
    if (stat(file.path, &details) != 0 || !S_ISREG(details.st_mode)) {
        return Problem::NotReadable;
    }
    const OpenFile opened(std::fopen(file.path, "rb"));
    if (!opened) {
        return Problem::NotReadable;
    }
    file.size = static_cast<uint64_t>(details.st_size);
    file.changed = details.st_mtime;
    Head head = {};
    if (std::fread(&head, 1, sizeof head, opened.get()) != sizeof head || head.magic != magic) {
        return Problem::NoModel;
    }
    file.flags = head.flags;
    file.system = head.system;
    file.graphics = head.graphics;
    const uint32_t version = head.flags & 0xffU;
    const auto *const format =
        std::ranges::find_if(formats, [&](const Format &one) { return one.kind == kind && one.file == index; });
    if (version != ((head.system & 0xfU) << 4U | (head.graphics & 0xfU)) || version == 0 ||
        (format != std::end(formats) && format->version != 0 && format->version != version)) {
        return Problem::OtherVersion;
    }
    if ((head.flags & ~0xffU) != notPacked) {
        return Problem::Packed;
    }
    const uint64_t system = head.system & 0x7ffffff0U;
    const uint64_t graphics = head.graphics & 0xfffffff0U;
    if (file.size != headSize + system + graphics || system == 0) {
        return Problem::WrongSize;
    }
    if (file.size > largest) {
        return Problem::TooLarge;
    }
    return kind == Kind::Car && head.first[1] >> 28U != systemPlace ? Problem::NoModel : Problem::None;
}

std::vector<ModelBox::Set> modelsIn(const std::string &folder, ModelBox::Kind kind) {
    Sets sets;
    for (const std::string &name : namesIn(folder)) {
        if (!isFolder(folder + "/" + name)) {
            addFile(sets, kind, folder, "", name);
            continue;
        }
        for (const std::string &inside : namesIn(folder + "/" + name)) {
            addFile(sets, kind, folder, name, inside);
        }
    }
    std::vector<Set> all;
    for (auto &[name, set] : sets) {
        for (int32_t i = 0; i < neededFiles(kind); i++) {
            if (set.files[i].path[0] == '\0') {
                addProblem(set, Problem::FileMissing, i);
            }
        }
        all.push_back(set);
    }
    return all;
}

ModelFolder::ModelFolder(const Game &game, uint64_t box, Places places, GameDataFolder &dataFolder)
    : game_(game), box_(box), places_(std::move(places)), dataFolder_(&dataFolder) {
    mkdir(places_.cars.c_str(), 0777);
    mkdir(places_.clothes.c_str(), 0777);
    /* Without anything that was on, there is nothing to do until the user opens the page. */
    const bool wasOn = !readFile(places_.memory.c_str()).value_or("").empty();
    const bool isThere = wasOn && (hasUsable(places_.cars, Kind::Car) || hasUsable(places_.clothes, Kind::Clothes));
    static_cast<void>(
        write(offsetof(ModelBox, startup), isThere ? ModelBox::Startup::Wanted : ModelBox::Startup::Nothing));
}

template <typename T> bool ModelFolder::write(size_t place, const T &value) const {
    return game_.process.write(box_ + place, bytesOf(value));
}

template <typename T> T ModelFolder::read(size_t place) const {
    return game_.process.read<T>(box_ + place).value_or(T{});
}

void ModelFolder::poll() {
    const auto asked = game_.process.read<uint32_t>(box_ + offsetof(ModelBox, asked));
    const auto done = game_.process.read<uint32_t>(box_ + offsetof(ModelBox, done));
    if (!asked || !done) {
        return;
    }
    if (*asked != *done) {
        answer(read<ModelBox::Act>(offsetof(ModelBox, act)));
        static_cast<void>(write(offsetof(ModelBox, done), *asked)); /* the next time will do */
    } else if (!sets_.empty() && polls_++ % pollsBetweenLooks == 0) {
        watch();
    }
}

void ModelFolder::answer(ModelBox::Act act) {
    bool isDone = false;
    static_cast<void>(write(offsetof(ModelBox, reason), std::array<char, sizeof ModelBox::reason>{}));
    switch (act) {
    case ModelBox::Act::List:
        isDone = list();
        break;
    case ModelBox::Act::Check:
        isDone = check();
        break;
    case ModelBox::Act::Mount:
        isDone = mount();
        break;
    case ModelBox::Act::Look:
        isDone = look();
        break;
    case ModelBox::Act::Remember:
        isDone = remember();
        break;
    case ModelBox::Act::Save:
        isDone = save();
        break;
    case ModelBox::Act::None:
        break;
    }
    static_cast<void>(
        write(offsetof(ModelBox, answer), isDone ? ModelBox::Answer::Done : ModelBox::Answer::NotPossible));
}

bool ModelFolder::refuse(const char *reason) const {
    std::array<char, sizeof ModelBox::reason> text = {};
    TextWriter(text.data(), text.size()).append(reason);
    static_cast<void>(write(offsetof(ModelBox, reason), text));
    log("models: ", reason);
    return false;
}

std::optional<std::string> ModelFolder::textInRoom() const {
    const auto size = read<uint32_t>(offsetof(ModelBox, size));
    std::string text(std::min(size, uint32_t{ModelBox::roomSize}), '\0');
    if (size > ModelBox::roomSize ||
        (size != 0 && !game_.process.readBytes(box_ + offsetof(ModelBox, room),
                                               {reinterpret_cast<uint8_t *>(text.data()), text.size()}))) {
        return std::nullopt;
    }
    return text;
}

bool ModelFolder::list() {
    sets_ = modelsIn(places_.cars, Kind::Car);
    const auto add = [this](const std::vector<Set> &sets) { sets_.insert(sets_.end(), sets.begin(), sets.end()); };
    add(modelsIn(places_.clothes, Kind::Clothes));
    add(savedIn(places_.exported, Kind::Car));
    add(savedIn(places_.exported, Kind::Clothes));
    if (sets_.size() > size_t{ModelBox::mostSets}) {
        log("models: only the first ", int{ModelBox::mostSets}, " of ", sets_.size(), " are used");
        sets_.resize(size_t{ModelBox::mostSets});
    }
    std::string memory = readFile(places_.memory.c_str()).value_or("");
    memory.resize(std::min(memory.size(), size_t{ModelBox::roomSize}));
    const Bytes setBytes(reinterpret_cast<const uint8_t *>(sets_.data()), sets_.size() * sizeof(Set));
    const Bytes memoryBytes(reinterpret_cast<const uint8_t *>(memory.data()), memory.size());
    log("models: ", sets_.size(), " in ", places_.cars, " and ", places_.clothes);
    for (size_t i = 0; i < std::min(sets_.size(), size_t{20}); i++) {
        const Set &set = sets_[i];
        log("models: ", static_cast<const char *>(set.model), " in \"", static_cast<const char *>(set.pack), "\": ",
            set.files[0].size, " + ", set.files[1].size, " + ", set.files[2].size, " bytes, problem ",
            static_cast<int>(set.problem), " of file ", int{set.problemFile});
    }
    const std::array<uint8_t, ModelBox::mostSets> none = {};
    return (sets_.empty() || game_.process.write(box_ + offsetof(ModelBox, sets), setBytes)) &&
           (memory.empty() || game_.process.write(box_ + offsetof(ModelBox, room), memoryBytes)) &&
           write(offsetof(ModelBox, size), static_cast<uint32_t>(memory.size())) &&
           write(offsetof(ModelBox, isUsed), none) && write(offsetof(ModelBox, wasTouched), none) &&
           write(offsetof(ModelBox, count), static_cast<int32_t>(sets_.size()));
}

bool ModelFolder::check() {
    if (game_.process.hidesCode()) {
        return refuse("This only works in the PKG version of the game");
    }
    const char *const problem = checkModelFunctions(game_);
    return problem ? refuse(problem) : true;
}

bool ModelFolder::mount() {
    if (game_.process.hidesCode()) {
        return refuse("This only works in the PKG version of the game");
    }
    const char *const problem = dataFolder_->open(places_.cars);
    return problem ? refuse(problem) : true;
}

/* A file whose triangles are not where they are in the game's own ones may still be fine. */
bool ModelFolder::look() const {
    const auto number = read<int32_t>(offsetof(ModelBox, number));
    if (number < 0 || static_cast<size_t>(number) >= sets_.size()) {
        return refuse("This model is not in the list any more");
    }
    const Set &set = sets_[static_cast<size_t>(number)];
    if (set.kind != Kind::Car || std::string_view(set.pack) == ModelBox::savedPack) {
        return true;
    }
    bool isFine = true;
    for (const ModelBox::File &file : set.files) {
        const MeshReport report = lookAtMesh(file.path);
        log("models: ", static_cast<const char *>(file.path), ": ", report.wrong, " of ", report.pieces,
            " pieces can not be drawn", report.isKnown ? "" : ", and not all were found");
        isFine = isFine && report.wrong == 0;
    }
    return isFine || refuse("Its triangles are still those for the PC");
}

bool ModelFolder::remember() const {
    const std::optional<std::string> text = textInRoom();
    if (!text) {
        return refuse("The list of what is on could not be read");
    }
    const bool isSaved = text->empty()
                             ? std::remove(places_.memory.c_str()) == 0 || access(places_.memory.c_str(), F_OK) != 0
                             : replaceSafely(places_.memory, *text);
    return isSaved || refuse("The list of what is on could not be saved");
}

/* In parts, into a file that gets its real name at the end. */
bool ModelFolder::save() const {
    auto letters = read<std::array<char, sizeof ModelBox::name>>(offsetof(ModelBox, name));
    letters.back() = '\0';
    const std::string name = letters.data();
    const auto start = read<uint64_t>(offsetof(ModelBox, start));
    const auto total = read<uint64_t>(offsetof(ModelBox, total));
    const std::optional<std::string> part = textInRoom();
    if (!part || !isNameToSave(name) || part->empty() || start + part->size() > total) {
        return refuse("This file can not be saved");
    }
    mkdir(places_.exported.c_str(), 0777);
    const std::string path = places_.exported + "/" + name;
    const std::string next = path + ".part";
    struct stat details = {};
    if (start != 0 && (stat(next.c_str(), &details) != 0 || static_cast<uint64_t>(details.st_size) != start)) {
        return refuse("The file changed while it was saved");
    }
    OpenFile file(std::fopen(next.c_str(), start == 0 ? "wb" : "ab"));
    const bool isWritten = file && std::fwrite(part->data(), 1, part->size(), file.get()) == part->size();
    if (!file || std::fclose(file.release()) != 0 || !isWritten) {
        return refuse("The file could not be saved. Is the console full?");
    }
    if (start + part->size() == total) {
        if (std::rename(next.c_str(), path.c_str()) != 0) {
            return refuse("The file could not get its name");
        }
        log("models: saved ", path, " (", total, " bytes)");
    }
    return true;
}

/* The game reads a file again whenever it needs it, so another one in its place would be read in the wrong way. */
void ModelFolder::watch() const {
    const auto isUsed = read<std::array<uint8_t, ModelBox::mostSets>>(offsetof(ModelBox, isUsed));
    for (size_t i = 0; i < sets_.size(); i++) {
        const size_t place = offsetof(ModelBox, wasTouched) + i;
        const bool isSame = isUsed[i] == 0 || std::ranges::all_of(sets_[i].files, [](const ModelBox::File &file) {
                                return file.path[0] == '\0' || isSameFile(file);
                            });
        if (!isSame && read<uint8_t>(place) == 0) {
            log("models: the files of ", static_cast<const char *>(sets_[i].model), " changed while they are in use");
            static_cast<void>(write(place, uint8_t{1}));
        }
    }
}

} // namespace ol::loader
