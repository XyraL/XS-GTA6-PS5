#include "check.hpp"
#include "fake_streamer.hpp"
#include "fake_street.hpp"
#include "fake_wardrobe.hpp"
#include "groups.hpp"

#include "self/custom_clothes.hpp"
#include "vehicle/custom_cars.hpp"

#include <array>

/* The pages Custom Cars and Custom Clothes, with a game that loads models. */

using namespace ol;

namespace {

using FileKind = streamer::FileKind;
using Street = FakeStreet;
using test::FakeStreamer;

struct Town {
    FakeStreamer streamer;
    test::FakeModelFolder folder{streamer};
    std::array<uint32_t, 3> banshee = {};

    Town() {
        test::start();
        Street::use();
        test::putRest(needs<vehicleNeeds>);
        streamer.connect();
        folder.tellStartup();
        for (size_t i = 0; i < banshee.size(); i++) {
            constexpr const char *names[] = {"banshee", "banshee_mid", "banshee_hi"};
            banshee[i] = streamer.addStock(FileKind::Fragment, names[i], FakeStreamer::makeFile(FileKind::Fragment));
        }
        FakeCopy::isPossible(true);
    }

    /* Whether the game takes more code, as the PKG version does. */
    struct FakeCopy {
        static void isPossible(bool is) { test::game.host.mods.isPossible = is; }
    };

    void openCars() {
        test::openMenu();
        test::choose("Vehicles Menu");
        CHECK(test::choose("Custom Cars"));
        folder.frames(20);
    }

    void openClothes() {
        test::openMenu();
        test::choose("Self Menu");
        test::choose("Player Model Menu");
        CHECK(test::choose("Custom Clothes"));
        folder.frames(20);
    }
};

const Item *rowOf(const Page &page, const std::string &label) {
    for (const Item &item : page.items) {
        if (item.label() == label) {
            return &item;
        }
    }
    return nullptr;
}

const Page &spawnPage() {
    return rowOf(customCarsPage, "Spawn your cars")->page();
}

std::string aboutOf(const Page &page, const std::string &label) {
    const Item *const row = rowOf(page, label);
    return row && row->explanation() ? row->explanation() : "";
}

} // namespace

TEST(aCarIsSwitchedOnAndSpawned) {
    Town town;
    town.openCars();
    CHECK(test::shows("No cars yet"));
    town.folder.addCar("My Pack", "banshee");
    town.folder.addCar("Other", "zentorno");
    town.folder.sets.back().problem = ModelBox::Problem::WrongSize;
    CHECK(test::choose("Look for new files"));
    town.folder.frames(20);
    CHECK(rowOf(customCarsPage, "No cars yet") == nullptr);
    CHECK_EQUAL(aboutOf(customCarsPage, "zentorno (Other)"), "One of its files is not whole. Send it again");

    const std::string name = "Banshee (My Pack)";
    CHECK(rowOf(customCarsPage, name) != nullptr);
    CHECK(town.streamer.isUntouched());
    CHECK(test::choose(name.c_str()));
    CHECK(rowOf(customCarsPage, name)->toggle());
    town.folder.frames(120);
    CHECK_EQUAL(aboutOf(customCarsPage, name), "On, but it was not seen in the game yet");
    CHECK(town.streamer.handleAt(town.banshee[0]) < 0x10000);

    CHECK(test::choose("Spawn your cars"));
    CHECK(test::choose(name.c_str()));
    town.folder.frames(20);
    CHECK_EQUAL(Street::carModels.size(), 1U);

    test::press(buttons::circle);
    CHECK(test::choose("Switch all off"));
    town.folder.frames(120);
    CHECK(!rowOf(customCarsPage, name)->toggle());
    CHECK_EQUAL(town.streamer.handleAt(town.banshee[0]), FakeStreamer::stockHandle(town.banshee[0]));
}

TEST(aCarThatIsOffIsSwitchedOnToSpawnIt) {
    Town town;
    town.folder.addCar("My Pack", "banshee");
    town.folder.addCar("Other", "zentorno");
    town.folder.sets.back().problem = ModelBox::Problem::WrongSize;
    town.streamer.load(town.banshee[0]); /* there is one on the street */
    town.openCars();
    CHECK(test::choose("Spawn your cars"));
    CHECK_EQUAL(aboutOf(spawnPage(), "zentorno (Other)"), "One of its files is not whole. Send it again");
    CHECK(test::choose("Banshee (My Pack)"));
    town.folder.frames(200);
    CHECK(Street::carModels.empty());
    CHECK(test::game.help.starts_with("Waits until the game's own one is gone"));
    CHECK(test::logged("banshee waits: the game uses its own file 0"));
    town.streamer.unload(town.banshee[0]);
    town.folder.frames(200);
    CHECK_EQUAL(Street::carModels.size(), 1U);
    town.folder.frames(200);
    CHECK_EQUAL(Street::carModels.size(), 1U);
}

TEST(theSpawnPageFillsWhileItIsOpen) {
    Town town;
    town.openCars();
    CHECK(test::choose("Spawn your cars"));
    CHECK(rowOf(spawnPage(), "No cars found") != nullptr);
    town.folder.addCar("My Pack", "banshee");
    lookForCustomModels();
    town.folder.frames(20);
    CHECK(rowOf(spawnPage(), "Banshee (My Pack)") != nullptr);
}

TEST(aCarThatIsRefusedSaysWhy) {
    Town town;
    town.folder.addCar("My Pack", "banshee");
    town.folder.problems[ModelBox::Act::Look] = "Its triangles are still those for the PC";
    town.openCars();
    CHECK(test::choose("Spawn your cars"));
    CHECK(test::choose("Banshee (My Pack)"));
    town.folder.frames(200);
    CHECK(Street::carModels.empty());
    CHECK(test::game.help.starts_with("Its triangles are still those for the PC"));
    CHECK(town.streamer.isUntouched());
}

TEST(theTestTakesACarOfTheGame) {
    Town town;
    for (const char *name : {"cypher", "cypher_mid", "cypher_hi"}) {
        town.streamer.addStock(FileKind::Fragment, name, FakeStreamer::makeFile(FileKind::Fragment));
    }
    Street::addModel(static_cast<uint64_t>(VehicleModel::Cypher));
    town.openCars();
    for (int32_t i = 1; i < 3; i++) { /* the second time they are saved already */
        CHECK(test::choose("Test custom cars"));
        for (int32_t k = 0; k < 400 && Street::carModels.size() < static_cast<size_t>(i); k++) {
            town.folder.frames(1);
        }
        CHECK_EQUAL(town.folder.exported.size(), 3U);
        CHECK_EQUAL(Street::carModels.size(), static_cast<size_t>(i));
        CHECK(test::game.help.starts_with("This Cypher came from a file"));
        town.folder.frames(500); /* the pretend game never finishes the first one */
    }
}

TEST(theTestSaysWhatWentWrong) {
    Town town;
    town.openCars();
    CHECK(test::choose("Test custom cars"));
    town.folder.frames(200);
    CHECK_EQUAL(test::game.help, "The game has no model with this name");
    CHECK(Street::carModels.empty());
    CHECK(town.streamer.isUntouched());
}

TEST(aCarOfTheGameIsSaved) {
    Town town;
    town.openCars();
    CHECK(test::choose("Save a car's files"));
    CHECK(test::choose(labelOf(groupOf(VehicleKind::Sports)).c_str()));
    CHECK(test::choose("Banshee"));
    town.folder.frames(60);
    CHECK_EQUAL(town.folder.exported.size(), 3U);
    test::press(buttons::circle);
    test::press(buttons::circle);
    town.folder.frames(20);
    CHECK_EQUAL(aboutOf(customCarsPage, "Last saved"), "Saved 3 files of banshee");
    CHECK(town.streamer.isUntouched());
}

TEST(otherCopiesOfTheGameSayThatItIsNotPossible) {
    Town town;
    Town::FakeCopy::isPossible(false);
    town.openCars();
    CHECK(rowOf(customCarsPage, "Not possible in this copy") != nullptr);
}

TEST(theCheckTellsItsResult) {
    Town town;
    town.openCars();
    CHECK(test::choose("Only check the game"));
    town.folder.frames(60);
    CHECK_EQUAL(aboutOf(customCarsPage, "Last result"), "All is as expected: models can be switched on");
    CHECK(town.streamer.isUntouched());
}

TEST(allModsOffMeansCarsToo) {
    Town town;
    town.folder.addCar("My Pack", "banshee");
    town.openCars();
    test::choose("Banshee (My Pack)");
    town.folder.frames(120);
    CHECK(customModel(0).state == CustomModel::State::On);
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::choose("Settings Menu");
    CHECK(test::choose("Disable all mods"));
    town.folder.frames(120);
    CHECK(customModel(0).state == CustomModel::State::Off);
}

/* --- Clothes ------------------------------------------------------------------------------------- */

namespace {

enum Id : uint32_t { Cap = 10, Tee = 20, Hoodie = 21, Chinos = 30 };

struct State {
    uint32_t id;
    uint32_t unknown;
    uint64_t model;
    uint64_t picture;
    uint8_t rest[0xa0];
};

/* Somebody in a shirt, with states for two pieces. */
struct Dressed {
    Town town;
    test::FakeWardrobe wardrobe;
    State tee = {.id = 1, .model = hashOf("tee_000_full"), .picture = 0xa1};
    State hoodie = {.id = 1, .model = hashOf("hoodie_000_full"), .picture = 0xb1};

    Dressed() {
        using Wardrobe = test::FakeWardrobe;
        wardrobe.sell(Cap, ClothesSlot::Hats, Wardrobe::men);
        wardrobe.sell(Tee, ClothesSlot::TShirts, Wardrobe::men);
        wardrobe.sell(Hoodie, ClothesSlot::Hoodies, Wardrobe::men);
        wardrobe.sell(Chinos, ClothesSlot::Trousers, Wardrobe::men);
        wardrobe.name(Tee, "Plain tee", "Red");
        wardrobe.name(Hoodie, "Warm hoodie", "Blue");
        wardrobe.wear({Cap, Tee, Hoodie, Chinos});
        fill(Tee, tee);
        fill(Hoodie, hoodie);
    }

    void fill(Id id, const State &state) {
        constexpr uint32_t one = 1;
        const void *const states = &state;
        std::memcpy(wardrobe.cardOf(id) + 0x8, &one, sizeof one);
        std::memcpy(wardrobe.cardOf(id) + 0xc, &one, sizeof one);
        std::memcpy(wardrobe.cardOf(id) + 0x10, &states, sizeof states);
    }

    [[nodiscard]] uint64_t pictureOf(Id id) {
        const State *state = nullptr;
        std::memcpy(&state, wardrobe.cardOf(id) + 0x10, sizeof state);
        return state->picture;
    }

    void pick(const std::string &name) {
        const Item *const row = rowOf(customClothesPage, "Piece");
        for (int32_t i = 0; i < 10 && row->choice().names[*row->choice().index] != name; i++) {
            test::select("Piece");
            test::press(buttons::padRight);
        }
        CHECK_EQUAL(row->choice().names[*row->choice().index], name);
    }
};

} // namespace

TEST(aPrintGoesFromOnePieceToAnother) {
    Dressed man;
    man.town.openClothes();
    CHECK(test::choose("Put the copied print on it")); /* nothing was copied yet */
    CHECK_EQUAL(man.pictureOf(Tee), 0xa1U);

    man.pick("Warm hoodie, Blue");
    CHECK(test::choose("Copy its print"));
    CHECK(test::shows("Warm hoodie, Blue"));
    man.pick("Plain tee, Red");
    CHECK(test::choose("Put the copied print on it"));
    CHECK_EQUAL(man.pictureOf(Tee), 0xb1U);
    bool wasOff = false;
    for (int32_t i = 0; i < 60; i++) {
        test::frames(1);
        wasOff = wasOff || man.wardrobe.worn() == std::vector<uint32_t>{Cap, Hoodie, Chinos};
    }
    CHECK(wasOff); /* so that the game looks at the picture again */
    CHECK(man.wardrobe.worn() == (std::vector<uint32_t>{Cap, Tee, Hoodie, Chinos}));

    CHECK(test::choose("Give it its own print back"));
    test::frames(60);
    CHECK_EQUAL(man.pictureOf(Tee), 0xa1U);
    CHECK(man.wardrobe.worn() == (std::vector<uint32_t>{Cap, Tee, Hoodie, Chinos}));
}

TEST(clothesFromFilesAreSwitchedOn) {
    Dressed man;
    const uint32_t tee = man.town.streamer.addStock(FileKind::Drawable, "tee_000_full", {});
    man.town.folder.addClothes("My Tee", "tee_000_full", false);
    man.town.streamer.load(tee);
    man.town.openClothes();
    man.pick("Plain tee, Red");
    CHECK(test::choose("tee_000_full (My Tee)"));
    man.town.folder.frames(120);
    CHECK_EQUAL(aboutOf(customClothesPage, "tee_000_full (My Tee)"),
                "Waits until nobody near you wears the game's own one. Take yours off");
    man.town.streamer.unload(tee);
    man.town.folder.frames(60);
    CHECK(man.town.streamer.handleAt(tee) < 0x10000);
    CHECK(test::choose("Use the picture in its model"));
    CHECK_EQUAL(man.pictureOf(Tee), 0xd2288f458ac8c7e2U);
}
