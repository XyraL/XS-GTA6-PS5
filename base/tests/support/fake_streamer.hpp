#pragma once

#include "core/model_box.hpp"
#include "core/streamer.hpp"
#include "game.hpp"
#include "ol/hash.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

/* Where the program starts and where its code ends. */
extern "C" const char __executable_start; // NOLINT(bugprone-reserved-identifier)
extern "C" const char etext;

namespace ol::test {

/*
 * The part of the game that loads models: archives with files of the game, and the list of files outside of them.
 *
 *     FakeStreamer streamer;
 *     const uint32_t body = streamer.addStock(streamer::FileKind::Fragment, "banshee", contents);
 *     streamer.load(body);
 */
class FakeStreamer {
  public:
    using Kind = streamer::FileKind;
    using Bytes = std::vector<uint8_t>;

    static constexpr uint32_t archive = 7;
    static constexpr uint32_t mostFiles = 4096; /* of the game and of the user */

    struct Row {
        uint32_t magic;
        uint32_t flags;
        uint32_t system;
        uint32_t graphics;
        uint64_t size;
        int64_t changed;
        const char *path;
        uint8_t kind;
        uint8_t unknown[7];
    };

    FakeStreamer() {
        current_ = this;
        std::ranges::fill(handles_, 0xffffffffU);
        setUpFiles();
        setUpModules();
        setUpManager();
        setUpArchives();
        connect();
    }

    ~FakeStreamer() {
        game.host.imageBase = 0;
        remove(addresses::codeEnd);
        current_ = nullptr;
    }
    FakeStreamer(const FakeStreamer &) = delete;
    FakeStreamer &operator=(const FakeStreamer &) = delete;

    /* After the core started again. */
    void connect() {
        put(addresses::rawFiles, &filesPointer_);
        put(addresses::rawFilesAdd, addPath);
        put(addresses::rawFilesOrder, stockOrder);
        put(addresses::streamModules, modulePointers_.data());
        put(addresses::streamManager, &managerPointer_);
        put(addresses::streamHandles, &handlesPointer_);
        put(addresses::streamResources, &resourcesPointer_);
        put(addresses::streamCanDrop, canDropIt);
        put(addresses::streamDrop, dropIt);
        put(addresses::fileDevice, deviceOf);
        put(addresses::diskRead, readDisk);
        put(addresses::memoryBatchesBegun, &batchesBegun);
        put(addresses::memoryBatchesDone, &batchesDone);
        put(addresses::archives, &archivesPointer_);
        game.host.imageBase = reinterpret_cast<uintptr_t>(&__executable_start);
        put(addresses::codeEnd, &etext);
    }

    /* A whole file with its head, whose contents start like those of the game. */
    static Bytes makeFile(Kind kind, uint32_t system = 0x1000, uint32_t graphics = 0x2000, uint8_t fill = 1) {
        const uint32_t version = versionOf(kind);
        const uint32_t words[] = {0x38435352, 0x1f00U | version, system | (version >> 4U), graphics | (version & 0xfU)};
        Bytes file(sizeof words + system + graphics, fill);
        std::memcpy(file.data(), words, sizeof words);
        const uint64_t start[] = {0, 0x50000040};
        std::memcpy(file.data() + sizeof words, start, sizeof start);
        return file;
    }

    /* Returns its index. `hasHead` is for an archive that keeps the 16 bytes too. */
    uint32_t addStock(Kind kind, const std::string &name, const Bytes &file, bool hasHead = true) {
        const auto number = static_cast<uint32_t>(stock_.size());
        const uint32_t index = (static_cast<uint32_t>(kind) * mostFiles) + number;
        stock_.push_back({.file = file, .hasHead = hasHead});
        names_[{kind, hashOf(name.c_str())}] = number;
        names_[{kind, textKeyOf(name.c_str())}] = number;
        handles_[index] = (archive << 16U) | number;
        resources_[index / 32] |= 1U << (index % 32);
        return index;
    }

    [[nodiscard]] uint32_t handleAt(uint32_t index) const { return handles_[index]; }
    void setHandleAt(uint32_t index, uint32_t handle) { handles_[index] = handle; }

    [[nodiscard]] static uint32_t stockHandle(uint32_t index) { return (archive << 16U) | (index % mostFiles); }

    void load(uint32_t index, bool isUsed = true) {
        set(loaded_, index, true);
        used_[index] = isUsed;
    }
    void unload(uint32_t index) {
        set(loaded_, index, false);
        used_[index] = false;
    }
    [[nodiscard]] bool isLoaded(uint32_t index) const { return (loaded_[index / 32] >> (index % 32) & 1U) != 0; }

    void ask(uint32_t index, bool isAsked) {
        auto &bits = lists_[index % lists];
        set(bits, index / lists, isAsked);
    }

    [[nodiscard]] uint32_t rowCount() const {
        uint32_t count = 0;
        std::memcpy(&count, files_.data() + 0x27a8, sizeof count);
        return count;
    }
    [[nodiscard]] const Row &row(uint32_t handle) const { return rows_[handle]; }

    /* Nothing of the game was changed: its objects have their own functions, and no file is on the list. */
    [[nodiscard]] bool isUntouched() const {
        const void *table = nullptr;
        std::memcpy(&table, files_.data(), sizeof table);
        return table == filesTable_.start() && disk_ == diskTable_.start() && rowCount() == 0 && drops == 0;
    }

    /* As the game's threads for loading read: 16 bytes into the file. */
    int64_t readBody(const std::string &path, std::vector<uint8_t> &out) {
        using Read = int64_t(void *disk, const char *file, uint64_t offset, uint8_t *to, int32_t size);
        Read *read = nullptr;
        std::memcpy(&read, static_cast<const uint8_t *>(disk_) + 0x68, sizeof(void *));
        return read(&disk_, path.c_str(), 16, out.data(), static_cast<int32_t>(out.size()));
    }

    /* What the files order function answers. */
    [[nodiscard]] uint32_t order() const {
        const uint8_t *table = nullptr;
        uint32_t (*function)() = nullptr;
        std::memcpy(&table, files_.data(), sizeof table);
        std::memcpy(&function, table + 0x188, sizeof(void *));
        return function();
    }

    /* Somebody else was here before. */
    void takeOver() {
        filesTable_.put(0x188, +[]() -> uint32_t { return 1; });
    }

    void takeOverDisk() {
        diskTable_.put(0x68, +[](void *, const char *, uint64_t, uint8_t *, int32_t) -> int64_t { return 0; });
    }

    /* A number that makes no sense. */
    void setRowCount(uint32_t count) { std::memcpy(files_.data() + 0x27a8, &count, sizeof count); }

    void setVersion(Kind kind, uint32_t version) {
        std::memcpy(modules_[static_cast<size_t>(kind)].data() + 0x2c, &version, sizeof version);
    }

    std::map<std::string, Bytes> disk; /* what the disk has */
    std::vector<int64_t> nextReads;    /* what the disk answers first: an error, or how much it reads at most */
    uint64_t batchesBegun = 0;
    uint64_t batchesDone = 0;
    int32_t drops = 0;
    bool isArchiveBroken = false;
    bool isStubborn = false; /* does not let go, whatever it says */

  private:
    static constexpr uint32_t lists = 503;

    /* The functions of an object. The game keeps something in front of them. */
    class Table {
      public:
        [[nodiscard]] const uint8_t *start() const { return bytes_.data() + before; }
        template <typename Function> void put(uint32_t place, Function *function) {
            std::memcpy(bytes_.data() + before + place, &function, sizeof function);
        }
        void putInFront(uint32_t distance, uint8_t value) { bytes_[before - distance] = value; }

      private:
        static constexpr uint32_t before = 0x20;
        alignas(16) std::array<uint8_t, before + 0x418> bytes_ = {};
    };

    struct Stock {
        Bytes file;
        bool hasHead;
    };

    struct Key {
        uint32_t kind;
        uint32_t unknown;
        uint64_t name;
    };

    static constexpr uint32_t versionOf(Kind kind) {
        switch (kind) {
        case Kind::Drawable:
            return 177;
        case Kind::Fragment:
            return 0x62;
        case Kind::TextureSet:
            return 3;
        case Kind::DrawableSet:
            break;
        }
        return 0x51;
    }

    template <typename Bits> static void set(Bits &bits, uint32_t index, bool isOn) {
        const uint32_t bit = 1U << (index % 32);
        bits[index / 32] = isOn ? bits[index / 32] | bit : bits[index / 32] & ~bit;
    }

    void setUpFiles() {
        filesTable_.put(0x188, stockOrder);
        filesTable_.put(0x2a8, keyOfFile);
        filesTable_.put(0x2b0, hashOfFile);
        filesTable_.put(0x2b8, kindOfFile);
        const void *table = filesTable_.start();
        std::memcpy(files_.data(), &table, sizeof table);
        for (uint32_t page = 0; page < mostFiles / 1024; page++) {
            const Row *const rows = &rows_[size_t{page} * 1024];
            std::memcpy(files_.data() + 0x25a8 + (page * sizeof rows), &rows, sizeof rows);
        }
        diskTable_.put(0x68, readDisk);
    }

    void setUpModules() {
        for (const Kind kind : {Kind::Drawable, Kind::Fragment, Kind::DrawableSet, Kind::TextureSet}) {
            const auto number = static_cast<size_t>(kind);
            Table &table = moduleTables_[number];
            table.put(0x18, findInModule);
            table.putInFront(0x15, kind == Kind::DrawableSet ? 0 : 1);
            const void *const start = table.start();
            const auto base = static_cast<uint32_t>(number) * mostFiles;
            std::memcpy(modules_[number].data(), &start, sizeof start);
            std::memcpy(modules_[number].data() + 8, &base, sizeof base);
            setVersion(kind, versionOf(kind));
            modulePointers_[number] = modules_[number].data();
        }
    }

    void setUpManager() {
        const void *const bits = loaded_.data();
        std::memcpy(manager_.data() + 0x16850, &bits, sizeof bits);
        for (uint32_t i = 0; i < lists; i++) {
            const void *const list = lists_[i].data();
            std::memcpy(manager_.data() + (size_t{i} * 0xa0) + 0x68, &list, sizeof list);
        }
    }

    void setUpArchives() {
        const void *const list = archiveList_.data();
        std::memcpy(archives_.data() + 0x10, &list, sizeof list);
        archiveList_[archive] = &archiveObject_;
        archiveTable_.put(0x78, +[](const void **object) -> const void * { return object; });
        archiveTable_.put(0x2d8, storedSize);
        archiveTable_.put(0x310, sizeWords);
        archiveTable_.put(0x320, openEntry);
        archiveTable_.put(0x68, readArchive);
        archiveObject_ = archiveTable_.start();
    }

    static uint32_t stockOrder() { return 7; }

    static uint32_t addPath(uint8_t *files, const char *path, int32_t /*add*/, uint32_t /*kind*/) {
        uint32_t count = 0;
        std::memcpy(&count, files + 0x27a8, sizeof count);
        if (count == mostFiles) {
            return 0xffff;
        }
        const std::string name = path;
        const auto endsWith = [&name](const char *ending) { return name.ends_with(ending); };
        Row &row = current_->rows_[count];
        row = {};
        row.path = path;
        row.kind = endsWith(".pft") ? 3 : (endsWith(".pdr") ? 2 : (endsWith(".pdd") ? 4 : 0xff));
        count++;
        std::memcpy(files + 0x27a8, &count, sizeof count);
        return count - 1;
    }

    static std::string nameOf(uint32_t handle) {
        const std::string path = current_->rows_[handle].path;
        const size_t start = path.rfind('/') + 1;
        return path.substr(start, path.rfind('.') - start);
    }

    static uint32_t kindOfFile(void * /*files*/, uint32_t handle) { return current_->rows_[handle].kind; }
    static uint32_t keyOfFile(void * /*files*/, uint32_t handle) { return textKeyOf(nameOf(handle).c_str()); }
    static uint64_t hashOfFile(void * /*files*/, uint32_t handle) { return hashOf(nameOf(handle).c_str()); }

    static uint32_t findInModule(const uint8_t *module, const Key *key) {
        uint32_t base = 0;
        std::memcpy(&base, module + 8, sizeof base);
        const auto kind = static_cast<Kind>(base / mostFiles);
        const bool isWide = kind != Kind::DrawableSet;
        const auto found = current_->names_.find({kind, key->name});
        const bool isGood = key->kind == (isWide ? 4U : 3U) && found != current_->names_.end();
        return isGood ? found->second : 0xffffffffU;
    }

    static uint32_t canDropIt(uint32_t index) { return 0xabcd00U | (current_->used_[index] ? 0U : 1U); }

    static void dropIt(void * /*manager*/, uint32_t index, uint32_t /*unknown*/) {
        current_->drops++;
        if (!current_->isStubborn) {
            current_->unload(index);
        }
    }

    static const void **deviceOf(const char *path, int32_t /*readOnly*/) {
        return std::string(path).starts_with("/data/") ? &current_->disk_ : nullptr;
    }

    static int64_t readDisk(void * /*disk*/, const char *path, uint64_t offset, uint8_t *to, int32_t size) {
        int64_t most = size;
        if (!current_->nextReads.empty()) {
            most = current_->nextReads.front();
            current_->nextReads.erase(current_->nextReads.begin());
            if (most <= 0 || most > INT32_MAX) {
                return most;
            }
        }
        const auto file = current_->disk.find(path);
        if (file == current_->disk.end()) {
            return static_cast<int32_t>(0x80020002);
        }
        const int64_t rest = std::max<int64_t>(static_cast<int64_t>(file->second.size() - offset), 0);
        const int64_t done = std::min({int64_t{size}, most, rest});
        std::memcpy(to, file->second.data() + offset, static_cast<size_t>(done));
        return done;
    }

    static const Stock &stockOf(uint32_t handle) { return current_->stock_[handle & 0xffffU]; }

    static uint32_t storedSize(void * /*reader*/, uint32_t handle) {
        const Stock &stock = stockOf(handle);
        return static_cast<uint32_t>(stock.file.size() - (stock.hasHead ? 0 : 16));
    }

    static uint64_t sizeWords(void * /*reader*/, uint32_t handle) {
        uint64_t words = 0;
        std::memcpy(&words, stockOf(handle).file.data() + 8, sizeof words);
        return words;
    }

    static uintptr_t openEntry(void * /*reader*/, uint32_t handle, uint64_t *start) {
        *start = 0x1000;
        return current_->isArchiveBroken ? UINT64_MAX : (handle & 0xffffU) + 1;
    }

    static int64_t readArchive(void * /*reader*/, uintptr_t file, uint64_t offset, uint8_t *to, int32_t size) {
        const Stock &stock = current_->stock_[file - 1];
        const size_t start = offset - 0x1000 + (stock.hasHead ? 0 : 16);
        const size_t done = std::min<size_t>({static_cast<size_t>(size), 0x3000, stock.file.size() - start});
        std::memcpy(to, stock.file.data() + start, done);
        return static_cast<int64_t>(done);
    }

    static inline FakeStreamer *current_ = nullptr;

    static constexpr uint32_t mostIndexes = mostFiles * 6;

    Table filesTable_;
    Table diskTable_;
    Table archiveTable_;
    std::array<Table, 6> moduleTables_;
    alignas(16) std::array<uint8_t, 0x27c0> files_ = {};
    std::vector<Row> rows_ = std::vector<Row>(mostFiles);
    std::array<std::array<uint8_t, 0x30>, 6> modules_ = {};
    std::array<const void *, 6> modulePointers_ = {};
    std::vector<uint8_t> manager_ = std::vector<uint8_t>(0x16860);
    std::array<uint32_t, mostIndexes / 32> loaded_ = {};
    std::array<uint32_t, mostIndexes / 32> resources_ = {};
    std::array<std::array<uint32_t, 4>, lists> lists_ = {};
    std::array<uint32_t, mostIndexes> handles_ = {};
    std::map<uint32_t, bool> used_;
    std::map<std::pair<Kind, uint64_t>, uint32_t> names_;
    std::vector<Stock> stock_;
    std::array<uint8_t, 0x28> archives_ = {};
    std::array<const void *, 16> archiveList_ = {};
    const void *archiveObject_ = nullptr;
    const void *disk_ = diskTable_.start();

    /* What the game's variables hold. */
    const void *filesPointer_ = files_.data();
    const void *managerPointer_ = manager_.data();
    const void *handlesPointer_ = handles_.data();
    const void *resourcesPointer_ = resources_.data();
    const void *archivesPointer_ = archives_.data();
};

/* The loader, with the files of the user. It also puts those on the disk of the game. */
class FakeModelFolder {
  public:
    explicit FakeModelFolder(FakeStreamer &streamer) : streamer_(&streamer) {}

    /* The three files of a car. */
    void addCar(const std::string &pack, const std::string &name, uint8_t fill = 2) {
        ModelBox::Set set = newSet(ModelBox::Kind::Car, pack, name);
        addFile(set.files[0], "cars/" + pack + "/" + name + ".pft", streamer::FileKind::Fragment, fill);
        addFile(set.files[1], "cars/" + pack + "/" + name + "_mid.pft", streamer::FileKind::Fragment, fill);
        addFile(set.files[2], "cars/" + pack + "/" + name + "_hi.pft", streamer::FileKind::Fragment, fill);
        sets.push_back(set);
    }

    void addClothes(const std::string &pack, const std::string &name, bool isNear = true) {
        ModelBox::Set set = newSet(ModelBox::Kind::Clothes, pack, name);
        addFile(set.files[0], "clothes/" + pack + "/" + name + ".pdr", streamer::FileKind::Drawable, 3);
        if (isNear) {
            addFile(set.files[1], "clothes/" + pack + "/" + name + "+hi.pdd", streamer::FileKind::DrawableSet, 3);
        }
        sets.push_back(set);
    }

    /* When the game starts. */
    void tellStartup() const {
        box().startup = memory.empty() || sets.empty() ? ModelBox::Startup::Nothing : ModelBox::Startup::Wanted;
    }

    void answer() {
        ModelBox &box = FakeModelFolder::box();
        if (isGone || box.asked == box.done) {
            return;
        }
        acts.push_back(box.act);
        const auto wrong = problems.find(box.act);
        box.answer = wrong == problems.end() ? ModelBox::Answer::Done : ModelBox::Answer::NotPossible;
        std::memset(box.reason, 0, sizeof box.reason);
        if (wrong != problems.end()) {
            std::memcpy(box.reason, wrong->second.data(), wrong->second.size());
        } else {
            act(box);
        }
        box.done = box.asked;
    }

    void frames(int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            test::frame();
            answer();
        }
    }

    [[nodiscard]] size_t count(ModelBox::Act act) const { return static_cast<size_t>(std::ranges::count(acts, act)); }

    static ModelBox &box() { return game.host.shared->models; }

    std::vector<ModelBox::Set> sets;
    std::string memory;
    std::map<ModelBox::Act, std::string> problems;
    std::vector<ModelBox::Act> acts; /* what it was asked for */
    std::map<std::string, std::vector<uint8_t>> exported;
    bool isGone = false;

  private:
    static ModelBox::Set newSet(ModelBox::Kind kind, const std::string &pack, const std::string &name) {
        ModelBox::Set set = {.kind = kind};
        std::memcpy(set.pack, pack.data(), pack.size());
        std::memcpy(set.model, name.data(), name.size());
        return set;
    }

    void addFile(ModelBox::File &file, const std::string &name, streamer::FileKind kind, uint8_t fill) const {
        const std::string path = "/data/xyralscripts/" + name;
        const FakeStreamer::Bytes contents = FakeStreamer::makeFile(kind, 0x3000, 0x1000, fill);
        file = {.size = contents.size(), .changed = 1000};
        std::memcpy(file.path, path.data(), path.size());
        std::memcpy(&file.flags, contents.data() + 4, 3 * sizeof(uint32_t));
        streamer_->disk[path] = contents;
    }

    /* As the loader does with those in the export folder. */
    void addSavedCars() {
        constexpr std::array<const char *, 3> endings = {".pft", "_mid.pft", "_hi.pft"};
        for (const auto &[name, contents] : exported) {
            const std::string model = name.substr(0, name.size() - 4);
            const auto isWhole = [&](const char *ending) { return exported.contains(model + ending); };
            const auto isKnown = [&](const ModelBox::Set &set) {
                return set.model == model && std::string(set.pack) == ModelBox::savedPack;
            };
            if (!std::ranges::all_of(endings, isWhole) || std::ranges::any_of(sets, isKnown)) {
                continue;
            }
            ModelBox::Set set = newSet(ModelBox::Kind::Car, ModelBox::savedPack, model);
            for (size_t i = 0; i < endings.size(); i++) {
                const std::string path = "/data/xyralscripts/export/" + model + endings[i];
                const FakeStreamer::Bytes &file = exported[model + endings[i]];
                set.files[i] = {.size = file.size(), .changed = 1000};
                std::memcpy(set.files[i].path, path.data(), path.size());
                std::memcpy(&set.files[i].flags, file.data() + 4, 3 * sizeof(uint32_t));
                streamer_->disk[path] = file;
            }
            sets.push_back(set);
        }
    }

    void act(ModelBox &box) {
        switch (box.act) {
        case ModelBox::Act::List:
            addSavedCars();
            std::ranges::copy(sets, box.sets);
            std::ranges::copy(memory, box.room);
            std::memset(box.isUsed, 0, sizeof box.isUsed);
            std::memset(box.wasTouched, 0, sizeof box.wasTouched);
            box.size = static_cast<uint32_t>(memory.size());
            box.count = static_cast<int32_t>(sets.size());
            break;
        case ModelBox::Act::Remember:
            memory = std::string(reinterpret_cast<const char *>(box.room), box.size);
            break;
        case ModelBox::Act::Save: {
            std::vector<uint8_t> &file = exported[box.name];
            if (box.start == 0) {
                file.clear();
            }
            file.insert(file.end(), box.room, box.room + box.size);
            break;
        }
        default:
            break;
        }
    }

    FakeStreamer *streamer_;
};

} // namespace ol::test
