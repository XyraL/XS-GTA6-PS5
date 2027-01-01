#include "check.hpp"
#include "wave_file.hpp"

#include "ol_loader/model_folder.hpp"
#include "ol_loader/model_mesh.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include <sys/stat.h>
#include <utime.h>

using namespace ol;
using namespace ol::loader;

namespace {

namespace fs = std::filesystem;
using Act = ModelBox::Act;
using Kind = ModelBox::Kind;
using Problem = ModelBox::Problem;

class NoMounts final : public Mounts {
  public:
    bool add(const std::string & /*folder*/, const std::string & /*place*/) override { return false; }
    bool remove(const std::string & /*place*/) override { return false; }
    [[nodiscard]] bool isReadOnly(const std::string & /*place*/) override { return false; }
};

/* A whole file for the console. */
std::string model(uint32_t version = 0x62, uint32_t system = 0x1000, uint32_t graphics = 0x2000,
                  uint32_t flags = 0x1f00) {
    const uint32_t head[] = {0x38435352, flags | version, system | (version >> 4U), graphics | (version & 0xfU)};
    const uint64_t start[] = {0, 0x50000040};
    std::string file(sizeof head + system + graphics, 'm');
    std::memcpy(file.data(), head, sizeof head);
    std::memcpy(file.data() + sizeof head, start, sizeof start);
    return file;
}

struct Corners {
    uint32_t a, b, c;
};

/* A car with one part, which has one piece with these triangles. */
std::string carWith(const std::vector<Corners> &triangles) {
    constexpr uint32_t system = 0x1000;
    std::string file = model(0x62, system, 0x1000);
    std::memset(file.data() + 16 + 0x18, 0, file.size() - 16 - 0x18);
    const auto put = [&file](size_t place, auto value) { std::memcpy(file.data() + 16 + place, &value, sizeof value); };
    const auto lead = [&put](size_t place, uint64_t to) { put(place, 0x50000000U | to); };
    lead(0x18, 0x100);         /* the drawable */
    lead(0x100 + 0x50, 0x200); /* its models for close up */
    lead(0x200, 0x240);
    put(0x208, uint16_t{1});
    lead(0x240, 0x280); /* the model */
    lead(0x280 + 8, 0x2c0);
    put(0x280 + 0x10, uint16_t{1});
    lead(0x2c0, 0x300); /* the part */
    lead(0x300 + 0x40, 0x380);
    lead(0x380, 0x3c0); /* its triangles */
    const auto count = static_cast<uint32_t>(triangles.size());
    put(0x3c0 + 8, 7 + count);
    put(0x3c0 + 0x18, uint64_t{0x60000000});
    put(system, 1U);
    put(system + 4, count);
    put(system + 12, (count - 1) << 7U);
    for (uint32_t i = 0; i < count; i++) {
        put(system + 28 + (i * 4), triangles[i].a | triangles[i].b << 7U | triangles[i].c << 14U);
    }
    return file;
}

/* Each triangle has one new vertex. The last one goes back to the first vertex after this many of them. */
std::vector<Corners> stripThatGoesBack(uint32_t vertices) {
    std::vector<Corners> triangles;
    for (uint32_t i = 0; i + 3 <= vertices; i++) {
        triangles.push_back({i, i + 1, i + 2});
    }
    triangles.push_back({0, vertices - 2, vertices - 1});
    return triangles;
}

std::string readAll(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

/* The folders on the console, and what the core does. */
struct Console {
    SongFolder folder;
    std::string root = folder.path();
    std::unique_ptr<ModelBox> box = std::make_unique<ModelBox>();
    GameDataFolder dataFolder{std::make_unique<NoMounts>(), "PPSA00001", root + "/shown.txt", root + "/sandbox", root};
    Build build = {.version = "1", .titleIds = {}, .imageBase = 0, .value = {}};
    std::unique_ptr<ModelFolder> models;

    explicit Console(const std::string &memory = "") {
        fs::create_directories(root + "/cars");
        fs::create_directories(root + "/clothes");
        if (!memory.empty()) {
            write("memory.txt", memory);
        }
    }

    void start() {
        box->startup = ModelBox::Startup::Unknown;
        const Game game = {.process = Process(1), .title = "PPSA00001", .build = &build, .base = 0};
        models = std::make_unique<ModelFolder>(game, reinterpret_cast<uint64_t>(box.get()),
                                               ModelFolder::Places{.cars = root + "/cars",
                                                                   .clothes = root + "/clothes",
                                                                   .exported = root + "/export",
                                                                   .memory = root + "/memory.txt"},
                                               dataFolder);
    }

    void write(const std::string &name, const std::string &contents) const {
        fs::create_directories(fs::path(root + "/" + name).parent_path());
        std::ofstream(root + "/" + name, std::ios::binary) << contents;
    }

    void addCar(const std::string &name) const {
        write("cars/" + name + ".pft", model());
        write("cars/" + name + "_mid.pft", model());
        write("cars/" + name + "_hi.pft", model());
    }

    ModelBox::Answer ask(Act act) {
        box->act = act;
        box->asked++;
        models->poll();
        CHECK_EQUAL(box->done, box->asked);
        return box->answer;
    }

    ModelBox::Answer save(const std::string &name, const std::string &part, uint64_t start, uint64_t total) {
        std::memset(box->name, 0, sizeof box->name);
        std::memcpy(box->name, name.data(), name.size());
        std::memcpy(box->room, part.data(), part.size());
        box->size = static_cast<uint32_t>(part.size());
        box->start = start;
        box->total = total;
        return ask(Act::Save);
    }

    void waitForLooks(uint32_t looks) const {
        for (uint32_t i = 0; i < looks * ModelFolder::pollsBetweenLooks; i++) {
            models->poll();
        }
    }
};

Problem problemOf(const std::string &contents, Kind kind = Kind::Car, int32_t index = 0) {
    const SongFolder folder;
    folder.write("file", contents);
    ModelBox::File file = {};
    const std::string path = folder.path() + "/file";
    std::memcpy(file.path, path.data(), path.size());
    return lookAtModel(file, kind, index);
}

} // namespace

TEST(modelFilesHaveNames) {
    const auto is = [](Kind kind, const char *name, const char *model, int32_t file) {
        const auto found = modelFileOf(kind, name);
        return found && found->model == model && found->file == file && !found->isForOthers;
    };
    CHECK(is(Kind::Car, "banshee.pft", "banshee", 0));
    CHECK(is(Kind::Car, "Banshee_MID.PFT", "banshee", 1));
    CHECK(is(Kind::Car, "banshee_hi.pft", "banshee", 2));
    CHECK(is(Kind::Clothes, "vest_000_full.pdr", "vest_000_full", 0));
    CHECK(is(Kind::Clothes, "vest_000_full+hi.pdd", "vest_000_full", 1));
    CHECK(!modelFileOf(Kind::Car, "readme.txt"));
    CHECK(!modelFileOf(Kind::Car, ".pft"));
    CHECK(!modelFileOf(Kind::Car, "vest.pdr"));
    CHECK(!modelFileOf(Kind::Clothes, "banshee.pft"));
    for (const char *name : {"banshee.zft", "banshee_hi.yft", "banshee_mid.zft"}) {
        const auto found = modelFileOf(Kind::Car, name);
        CHECK(found && found->isForOthers && found->model == "banshee");
    }
}

TEST(looksAtTheStartOfAModel) {
    CHECK(problemOf(model()) == Problem::None);
    CHECK(problemOf("") == Problem::NoModel);
    CHECK(problemOf("RSC8") == Problem::NoModel);
    CHECK(problemOf(std::string(5000, 'x')) == Problem::NoModel);
    CHECK(problemOf("RSC7" + model().substr(4)) == Problem::NoModel);
    CHECK(problemOf(model(0x63)) == Problem::OtherVersion);
    CHECK(problemOf(model(177)) == Problem::OtherVersion);
    CHECK(problemOf(model(177), Kind::Clothes, 0) == Problem::None);
    CHECK(problemOf(model(), Kind::Clothes, 0) == Problem::OtherVersion);
    CHECK(problemOf(model(0x41), Kind::Clothes, 1) == Problem::None); /* nobody knows that one yet */
    CHECK(problemOf(model(0x62, 0x1000, 0x2000, 0)) == Problem::Packed);
    CHECK(problemOf(model().substr(0, 0x2000)) == Problem::WrongSize);
    CHECK(problemOf(model() + "x") == Problem::WrongSize);
    CHECK(problemOf(model(0x62, 0x1000, 64U << 20U)) == Problem::TooLarge);

    std::string versionsDiffer = model();
    versionsDiffer[4] = 0x61;
    CHECK(problemOf(versionsDiffer) == Problem::OtherVersion);
    std::string noPointer = model();
    std::memset(noPointer.data() + 24, 0, 8);
    CHECK(problemOf(noPointer) == Problem::NoModel);

    ModelBox::File missing = {.path = "/nowhere/at/all.pft"};
    CHECK(lookAtModel(missing, Kind::Car, 0) == Problem::NotReadable);
}

TEST(doesNothingUntilItIsAsked) {
    Console console;
    console.addCar("My Banshee/banshee");
    console.start();
    console.waitForLooks(3);
    CHECK(console.box->startup == ModelBox::Startup::Nothing);
    CHECK_EQUAL(console.box->count, 0);
    CHECK(!fs::exists(console.root + "/export"));
    CHECK(!fs::exists(console.root + "/memory.txt"));
}

TEST(tellsWhetherSomethingWasOn) {
    Console console("on car 1 banshee My Banshee\n");
    console.start();
    CHECK(console.box->startup == ModelBox::Startup::Nothing);
    console.addCar("My Banshee/banshee");
    console.start();
    CHECK(console.box->startup == ModelBox::Startup::Wanted);
    console.write("cars/My Banshee/banshee_hi.pft", "cut off");
    console.start();
    CHECK(console.box->startup == ModelBox::Startup::Nothing);
}

TEST(makesTheFolders) {
    Console console;
    fs::remove_all(console.root + "/cars");
    fs::remove_all(console.root + "/clothes");
    console.start();
    CHECK(fs::is_directory(console.root + "/cars"));
    CHECK(fs::is_directory(console.root + "/clothes"));
}

TEST(listsModels) {
    Console console("on car 1 banshee B\n");
    console.addCar("My Banshee/Banshee");
    console.addCar("emerus"); /* without a folder of its own */
    console.write("cars/Half/tempesta.pft", model());
    console.write("cars/Half/tempesta_hi.pft", model());
    console.write("cars/Half/readme.txt", "hello");
    console.write("cars/Pc/infernus2.zft", model());
    console.write("cars/Two/banshee.pft", "broken");
    console.write("cars/.hidden/banshee.pft", model());
    console.write("cars/Name/ban shee.pft", model());
    console.write("clothes/vest_000_full.pdr", model(177));
    console.write("clothes/Cap/cap_000_full+hi.pdd", model(0x41));
    console.write("export/coquette.pft", model());
    console.write("export/coquette_mid.pft", model());
    console.write("export/coquette_hi.pft", model());
    console.write("export/coquette_hi.pft.part", "half");
    console.start();
    CHECK(console.ask(Act::List) == ModelBox::Answer::Done);
    CHECK_EQUAL(console.box->count, 9);
    const auto find = [&console](const std::string &pack, const std::string &name) {
        for (int32_t i = 0; i < console.box->count; i++) {
            const ModelBox::Set &set = console.box->sets[i];
            if (set.pack == pack && set.model == name) {
                return set;
            }
        }
        CHECK(false);
        return ModelBox::Set{};
    };
    const ModelBox::Set banshee = find("My Banshee", "banshee");
    CHECK(banshee.problem == Problem::None);
    CHECK_EQUAL(banshee.files[1].path, console.root + "/cars/My Banshee/Banshee_mid.pft");
    CHECK_EQUAL(banshee.files[1].flags, 0x1f62U);
    CHECK_EQUAL(banshee.files[1].system, 0x1006U);
    CHECK_EQUAL(banshee.files[1].graphics, 0x2002U);
    CHECK_EQUAL(banshee.files[1].size, 0x3010U);
    CHECK(banshee.files[1].changed != 0);
    CHECK(find("", "emerus").problem == Problem::None);
    CHECK(find("Half", "tempesta").problem == Problem::FileMissing);
    CHECK_EQUAL(find("Half", "tempesta").problemFile, 1);
    CHECK(find("Pc", "infernus2").problem == Problem::OtherPlatform);
    CHECK(find("Two", "banshee").problem == Problem::NoModel);
    CHECK(find("Name", "ban shee").problem == Problem::NameNotPossible);
    CHECK(find("", "vest_000_full").kind == Kind::Clothes);
    CHECK(find("", "vest_000_full").problem == Problem::None);
    CHECK(find("Cap", "cap_000_full").problem == Problem::FileMissing);
    CHECK(find(ModelBox::savedPack, "coquette").problem == Problem::None);
    CHECK_EQUAL(std::string(reinterpret_cast<char *>(console.box->room), console.box->size), "on car 1 banshee B\n");
}

/* The mesh of a car for the PC works there, but not on this console. */
TEST(looksAtTheTriangles) {
    const Console console;
    const auto look = [&console](const std::string &file) {
        console.write("car.pft", file);
        return lookAtMesh(console.root + "/car.pft");
    };
    const MeshReport good = look(carWith(stripThatGoesBack(20)));
    CHECK(good.isKnown);
    CHECK_EQUAL(good.pieces, 1);
    CHECK_EQUAL(good.wrong, 0);
    CHECK_EQUAL(look(carWith(stripThatGoesBack(33))).wrong, 0);
    CHECK_EQUAL(look(carWith(stripThatGoesBack(34))).wrong, 1);
    CHECK_EQUAL(look(carWith({{0, 2, 1}})).wrong, 1); /* 2 is not the next one */
    CHECK_EQUAL(look(carWith({{0, 1, 2}, {2, 1, 4}})).wrong, 1);

    CHECK(!lookAtMesh(console.root + "/nothing.pft").isKnown);
    CHECK(!look("RSC8").isKnown);
    CHECK(!look(model()).isKnown);
    /* Files that are cut off or have a strange address or size in them. */
    const std::string car = carWith(stripThatGoesBack(20));
    for (size_t size = 0; size < car.size(); size += 61) {
        CHECK_EQUAL(look(car.substr(0, size)).wrong, 0);
    }
    for (size_t place = 8; place < 0x420; place++) {
        for (const char value : {'\x00', '\x7f', '\xff'}) {
            std::string strange = car;
            strange[place] = value;
            CHECK(look(strange).wrong <= 1);
        }
    }
    std::string tooMany = car;
    std::memset(tooMany.data() + 16 + 0x1000, '\xff', 12);
    CHECK(!look(tooMany).isKnown);
}

TEST(carsForThePcStayOut) {
    Console console;
    const std::string good = carWith(stripThatGoesBack(20));
    const std::string bad = carWith(stripThatGoesBack(60));
    for (const char *const ending : {".pft", "_mid.pft", "_hi.pft"}) {
        console.write(std::string("cars/A/banshee") + ending, good);
        console.write(std::string("cars/B/banshee") + ending, std::string(ending) == "_mid.pft" ? bad : good);
        console.write(std::string("cars/C/banshee") + ending, model()); /* nobody knows */
        console.write(std::string("export/cypher") + ending, bad);      /* but the game has it like that */
    }
    console.write("clothes/vest_000_full.pdr", model(177));
    console.start();
    CHECK(console.ask(Act::List) == ModelBox::Answer::Done);
    CHECK_EQUAL(console.box->count, 5);
    for (int32_t i = 0; i < console.box->count; i++) {
        console.box->number = i;
        const bool isBad = std::string(console.box->sets[i].pack) == "B";
        CHECK(console.ask(Act::Look) == (isBad ? ModelBox::Answer::NotPossible : ModelBox::Answer::Done));
        CHECK_EQUAL(console.box->reason, isBad ? "Its triangles are still those for the PC" : "");
    }
    for (const int32_t number : {-1, 5}) {
        console.box->number = number;
        CHECK(console.ask(Act::Look) == ModelBox::Answer::NotPossible);
    }
}

TEST(pathsThatAreTooLong) {
    Console console;
    const std::string longName(60, 'f');
    console.addCar(longName + "/banshee"); /* no room for the folder */
    console.addCar("A/" + std::string(70, 'm'));
    console.addCar("B/" + std::string(235, 'm'));
    console.start();
    console.ask(Act::List);
    CHECK_EQUAL(console.box->count, 3);
    for (int32_t i = 0; i < console.box->count; i++) {
        CHECK(console.box->sets[i].problem != Problem::None);
    }
}

TEST(aThousandFiles) {
    Console console;
    for (int32_t i = 0; i < 334; i++) {
        console.addCar("Pack " + std::to_string(i % 10) + "/car" + std::to_string(i));
    }
    console.start();
    console.ask(Act::List);
    CHECK_EQUAL(console.box->count, 334);
    for (int32_t i = 334; i < 450; i++) {
        console.addCar("More/car" + std::to_string(i));
    }
    console.ask(Act::List);
    CHECK_EQUAL(console.box->count, ModelBox::mostSets);
    for (int32_t i = 0; i < console.box->count; i++) {
        CHECK(console.box->sets[i].problem == Problem::None);
    }
}

TEST(noticesFilesThatChangeInUse) {
    Console console;
    console.addCar("A/banshee");
    console.addCar("B/emerus");
    console.start();
    console.ask(Act::List);
    console.box->isUsed[0] = 1;
    console.waitForLooks(3);
    CHECK_EQUAL(console.box->wasTouched[0], 0);

    /* Another size. */
    console.write("cars/B/emerus.pft", "other");
    console.write("cars/A/banshee.pft", "other");
    console.waitForLooks(2);
    CHECK_EQUAL(console.box->wasTouched[0], 1);
    CHECK_EQUAL(console.box->wasTouched[1], 0); /* nobody uses that one */

    console.addCar("A/banshee");
    console.ask(Act::List);
    CHECK_EQUAL(console.box->isUsed[0], 0);
    CHECK_EQUAL(console.box->wasTouched[0], 0);

    /* Only another time. */
    console.box->isUsed[0] = 1;
    const utimbuf old = {.actime = 1000, .modtime = 1000};
    CHECK_EQUAL(utime((console.root + "/cars/A/banshee_hi.pft").c_str(), &old), 0);
    console.waitForLooks(2);
    CHECK_EQUAL(console.box->wasTouched[0], 1);

    console.ask(Act::List);
    console.box->isUsed[0] = 1;
    fs::remove(console.root + "/cars/A/banshee_mid.pft");
    console.waitForLooks(2);
    CHECK_EQUAL(console.box->wasTouched[0], 1);
}

TEST(remembersWhatIsOn) {
    Console console;
    console.start();
    const std::string text = "try car 1 banshee B\n";
    std::memcpy(console.box->room, text.data(), text.size());
    console.box->size = static_cast<uint32_t>(text.size());
    CHECK(console.ask(Act::Remember) == ModelBox::Answer::Done);
    CHECK_EQUAL(readAll(console.root + "/memory.txt"), text);
    CHECK(!fs::exists(console.root + "/memory.txt.new"));

    console.box->size = 0;
    CHECK(console.ask(Act::Remember) == ModelBox::Answer::Done);
    CHECK(!fs::exists(console.root + "/memory.txt"));
    CHECK(console.ask(Act::Remember) == ModelBox::Answer::Done);

    console.box->size = ModelBox::roomSize + 1;
    CHECK(console.ask(Act::Remember) == ModelBox::Answer::NotPossible);
    CHECK(console.box->reason[0] != '\0');

    /* A folder is in the way, so nothing can be written. */
    fs::create_directories(console.root + "/memory.txt/x");
    console.box->size = 4;
    CHECK(console.ask(Act::Remember) == ModelBox::Answer::NotPossible);
}

TEST(savesAFileInParts) {
    Console console;
    console.start();
    const std::string file = model();
    CHECK(console.save("banshee_hi.pft", file.substr(0, 0x1000), 0, file.size()) == ModelBox::Answer::Done);
    CHECK(!fs::exists(console.root + "/export/banshee_hi.pft"));
    CHECK(console.save("banshee_hi.pft", file.substr(0x1000), 0x1000, file.size()) == ModelBox::Answer::Done);
    CHECK_EQUAL(readAll(console.root + "/export/banshee_hi.pft"), file);
    CHECK(!fs::exists(console.root + "/export/banshee_hi.pft.part"));

    /* A part in the wrong place, more than the whole, and names that lead elsewhere. */
    CHECK(console.save("banshee.pft", "abcd", 4, 8) == ModelBox::Answer::NotPossible);
    CHECK(console.save("banshee.pft", "abcd", 0, 3) == ModelBox::Answer::NotPossible);
    CHECK(console.save("banshee.pft", "", 0, 3) == ModelBox::Answer::NotPossible);
    for (const char *name : {"../banshee.pft", "a/b.pft", "banshee.txt", ".pft", "", "banshee.pft/"}) {
        CHECK(console.save(name, "abcd", 0, 4) == ModelBox::Answer::NotPossible);
    }
    CHECK_EQUAL(std::distance(fs::directory_iterator(console.root + "/export"), fs::directory_iterator()), 1);
    CHECK(!fs::exists(console.root + "/banshee.pft"));
}

TEST(saysWhatIsNotPossible) {
    Console console;
    console.start();
    /* Every address of this version is unknown, and nothing can be mounted here. */
    for (uint64_t &value : console.build.value) {
        value = unknownOffset;
    }
    CHECK(console.ask(Act::Check) == ModelBox::Answer::NotPossible);
    CHECK_EQUAL(console.box->reason, "This version of the game is not known well enough for it");
    CHECK(console.ask(Act::Mount) == ModelBox::Answer::NotPossible);
    CHECK(console.box->reason[0] != '\0');
    CHECK(console.ask(Act::None) == ModelBox::Answer::NotPossible);
    CHECK(console.ask(Act::List) == ModelBox::Answer::Done);
    CHECK_EQUAL(console.box->reason, "");
}
