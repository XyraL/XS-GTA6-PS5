#include "check.hpp"
#include "wave_file.hpp"

#include "ol_loader/game_data_folder.hpp"

#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

using namespace ol::loader;

namespace {

namespace fs = std::filesystem;

/* Shows a folder with a link, and remembers what it was asked for. */
class FakeMounts final : public Mounts {
  public:
    struct Record {
        std::vector<std::string> added;
        std::vector<std::string> removed;
        bool isPossible = true;
        bool isWritable = false;
        bool showsNothing = false;
        int32_t busyFor = 0; /* removals that fail */
    };

    explicit FakeMounts(Record &record) : record_(&record) {}

    bool add(const std::string &folder, const std::string &place) override {
        record_->added.push_back(place);
        if (!record_->isPossible) {
            return false;
        }
        if (!record_->showsNothing) {
            fs::remove(place); /* the empty folder there */
            fs::create_directory_symlink(folder, place);
        }
        return true;
    }

    bool remove(const std::string &place) override {
        if (record_->busyFor-- > 0) {
            return false;
        }
        record_->removed.push_back(place);
        if (fs::is_symlink(place)) {
            fs::remove(place);
            fs::create_directory(place);
        }
        return true;
    }

    [[nodiscard]] bool isReadOnly(const std::string & /*place*/) override { return !record_->isWritable; }

  private:
    Record *record_;
};

/* A console with one running title. */
struct Console {
    SongFolder folder;
    FakeMounts::Record record;
    std::string root = folder.path();
    std::string data = root + "/data";
    std::string cars = data + "/menu/cars";
    std::string file = data + "/menu/shown_folder.txt";
    std::string sandboxes = root + "/sandbox";
    std::string place = sandboxes + "/PPSA00001_003" + data; /* on the console, the data folder is /data */

    Console() {
        fs::create_directories(cars);
        fs::create_directories(sandboxes + "/PPSA00001_003/app0");
        fs::create_directories(fs::path(place).parent_path());
        fs::create_directories(sandboxes + "/PPSA00002_001/app0");
    }

    [[nodiscard]] GameDataFolder open() {
        return {std::make_unique<FakeMounts>(record), "PPSA00001", file, sandboxes, data};
    }
};

} // namespace

TEST(nothingIsMountedByItself) {
    Console console;
    { const GameDataFolder folder = console.open(); }
    CHECK(console.record.added.empty());
    CHECK(console.record.removed.empty());
    CHECK(!fs::exists(console.place));
}

/* As a loader does that ends without taking the folder away. */
void leaveBehind(Console &console) {
    fs::create_directory_symlink(console.data, console.place);
    std::ofstream(console.file) << console.place;
}

TEST(takesCareOfWhatTheLastLoaderLeft) {
    Console console;
    leaveBehind(console);
    {
        GameDataFolder folder = console.open();
        CHECK(folder.open(console.cars) == nullptr);
        CHECK(console.record.added.empty());
        CHECK(console.record.removed.empty());
    }
    CHECK_EQUAL(console.record.removed.size(), 1U);
    CHECK(!fs::exists(console.place));
    CHECK(!fs::exists(console.file));

    /* The game started again since, with another number. */
    leaveBehind(console);
    fs::rename(console.sandboxes + "/PPSA00001_003/app0", console.sandboxes + "/app0");
    fs::create_directories(console.sandboxes + "/PPSA00001_004/app0");
    {
        const GameDataFolder folder = console.open();
        CHECK_EQUAL(console.record.removed.size(), 2U);
    }
    CHECK_EQUAL(console.record.removed.size(), 2U);
    CHECK(!fs::exists(console.file));
}

TEST(aFileThatIsOldOrWrongDoesNothing) {
    Console console;
    for (const std::string &text : {console.place, std::string("/"), console.data, std::string(),
                                    console.sandboxes + "/PPSA00002_001" + console.data}) {
        std::ofstream(console.file) << text;
        const GameDataFolder folder = console.open();
        CHECK(!fs::exists(console.file));
    }
    CHECK(console.record.removed.empty());
}

TEST(showsTheFolderAndTakesItAwayAgain) {
    Console console;
    {
        GameDataFolder folder = console.open();
        CHECK(folder.open(console.cars) == nullptr);
        CHECK(fs::exists(console.file));
        CHECK(fs::is_directory(console.sandboxes + "/PPSA00001_003" + console.cars));
        CHECK(folder.open(console.cars) == nullptr); /* once is enough */
        CHECK_EQUAL(console.record.added.size(), 1U);
        CHECK_EQUAL(console.record.added[0], console.place);
    }
    CHECK_EQUAL(console.record.removed.size(), 1U);
    CHECK(!fs::exists(console.place));
    CHECK(!fs::exists(console.file));
    CHECK(fs::is_directory(console.cars));
}

TEST(waitsUntilTheFolderIsFree) {
    Console console;
    console.record.busyFor = 2;
    GameDataFolder folder = console.open();
    CHECK(folder.open(console.cars) == nullptr);
    folder.close();
    CHECK_EQUAL(console.record.removed.size(), 1U);
    folder.close();
    CHECK_EQUAL(console.record.removed.size(), 1U);
}

/* There is never a second one next to one that did not go. */
TEST(noSecondFolderWhileTheOldOneIsThere) {
    Console console;
    leaveBehind(console);
    fs::rename(console.sandboxes + "/PPSA00001_003/app0", console.sandboxes + "/app0");
    fs::create_directories(console.sandboxes + "/PPSA00001_004/app0");
    console.record.busyFor = 1000;
    {
        GameDataFolder folder = console.open();
        CHECK_EQUAL(std::string(folder.open(console.cars)),
                    "The folder of the game before is still there. Restart the console");
        CHECK(console.record.added.empty());
        CHECK(fs::exists(console.file));
        console.record.busyFor = 0;
    }
    CHECK_EQUAL(console.record.removed.size(), 1U);
    CHECK(!fs::exists(console.file));
}

/* The console restarted since, and another mod loader made the same folder. */
TEST(anOldFileDoesNotTakeTheFolderOfSomebodyElse) {
    Console console;
    console.record.isWritable = true;
    leaveBehind(console);
    {
        const GameDataFolder folder = console.open();
        CHECK(!fs::exists(console.file));
    }
    CHECK(console.record.removed.empty());
    CHECK(fs::exists(console.place));
}

/* A folder that does not go stays for the next loader. */
TEST(remembersAFolderThatDoesNotGo) {
    Console console;
    console.record.busyFor = 1000;
    {
        GameDataFolder folder = console.open();
        CHECK(folder.open(console.cars) == nullptr);
    }
    CHECK(console.record.removed.empty());
    CHECK(fs::exists(console.file));
    console.record.busyFor = 0;
    { const GameDataFolder folder = console.open(); }
    CHECK_EQUAL(console.record.removed.size(), 1U);
    CHECK(!fs::exists(console.place));
    CHECK(!fs::exists(console.file));
}

TEST(leavesAFolderOfSomebodyElse) {
    Console console;
    fs::create_directory(console.place);
    {
        GameDataFolder folder = console.open();
        CHECK(folder.open(console.cars) != nullptr);
    }
    CHECK(console.record.added.empty());
    CHECK(fs::exists(console.place));

    /* One that shows our files is as good as our own. */
    fs::remove(console.place);
    fs::create_directory_symlink(console.data, console.place);
    {
        GameDataFolder folder = console.open();
        CHECK(folder.open(console.cars) == nullptr);
    }
    CHECK(console.record.added.empty());
    CHECK(console.record.removed.empty());
    CHECK(fs::exists(console.place));
}

TEST(undoesAMountThatIsNotAsItShouldBe) {
    Console console;
    console.record.isPossible = false;
    GameDataFolder folder = console.open();
    CHECK(folder.open(console.cars) != nullptr);
    CHECK(console.record.removed.empty());
    CHECK(!fs::exists(console.place));
    CHECK(!fs::exists(console.file));

    console.record.isPossible = true;
    console.record.isWritable = true;
    CHECK(folder.open(console.cars) != nullptr);
    CHECK_EQUAL(console.record.removed.size(), 1U);
    CHECK(!fs::exists(console.place));

    console.record.isWritable = false;
    console.record.showsNothing = true;
    CHECK(folder.open(console.cars) != nullptr);
    CHECK_EQUAL(console.record.removed.size(), 2U);
    CHECK(!fs::exists(console.place));

    /* And then it works. */
    console.record.showsNothing = false;
    CHECK(folder.open(console.cars) == nullptr);
}

TEST(needsToKnowWhichSandboxItIs) {
    Console console;
    fs::create_directories(console.sandboxes + "/PPSA00001_004/app0"); /* two of them */
    GameDataFolder folder = console.open();
    CHECK(folder.open(console.cars) != nullptr);
    fs::remove_all(console.sandboxes + "/PPSA00001_004");
    fs::remove_all(console.sandboxes + "/PPSA00001_003/app0");
    CHECK(folder.open(console.cars) != nullptr);
    fs::remove_all(console.sandboxes);
    CHECK(folder.open(console.cars) != nullptr);
    CHECK(console.record.added.empty());
}
