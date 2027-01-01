#include "check.hpp"
#include "fake_streamer.hpp"
#include "game.hpp"

#include "ol/custom_models.hpp"
#include "ol/ol.hpp"

#include <array>
#include <span>

using namespace ol;

namespace {

using Act = ModelBox::Act;
using FileKind = streamer::FileKind;
using State = CustomModel::State;

constexpr int32_t aWhile = 120;

/* The game with one car in its archives, and the loader. */
struct Game {
    test::FakeStreamer streamer;
    test::FakeModelFolder folder{streamer};
    std::array<uint32_t, 3> banshee = {}; /* its three places */

    Game() {
        test::start();
        streamer.connect();
        folder.tellStartup();
        banshee = addCar("banshee");
    }

    std::array<uint32_t, 3> addCar(const std::string &name) {
        return {streamer.addStock(FileKind::Fragment, name, test::FakeStreamer::makeFile(FileKind::Fragment)),
                streamer.addStock(FileKind::Fragment, name + "_mid", test::FakeStreamer::makeFile(FileKind::Fragment)),
                streamer.addStock(FileKind::Fragment, name + "_hi", test::FakeStreamer::makeFile(FileKind::Fragment))};
    }

    /* The same game closes and starts again: the files of the user are still there. */
    void restart() {
        test::start();
        streamer.connect();
        folder.tellStartup();
    }

    void look() {
        lookForCustomModels();
        folder.frames(5);
    }

    [[nodiscard]] bool hasOwn(const std::array<uint32_t, 3> &places) const {
        return std::ranges::all_of(places, [this](uint32_t place) { return streamer.handleAt(place) < 0x10000; });
    }

    [[nodiscard]] bool hasStock(const std::array<uint32_t, 3> &places) const {
        return std::ranges::all_of(places, [this](uint32_t place) {
            return streamer.handleAt(place) == test::FakeStreamer::stockHandle(place);
        });
    }

    /* Looks for the files and switches the first one on. */
    void switchOn() {
        look();
        CHECK(switchCustomModel(0, true));
        folder.frames(aWhile);
    }
};

std::string textOf(int32_t number) {
    return customModel(number).text;
}

} // namespace

TEST(nothingHappensWithoutModels) {
    Game game;
    game.folder.tellStartup();
    game.folder.frames(600);
    CHECK(game.folder.acts.empty());
    CHECK(game.streamer.isUntouched());

    /* Neither when the user only looks at the page. */
    game.look();
    CHECK_EQUAL(customModelCount(), 0);
    game.folder.addCar("My Banshee", "banshee");
    game.look();
    game.folder.frames(600);
    CHECK_EQUAL(customModelCount(), 1);
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(game.folder.count(Act::Check), 0U);
    CHECK_EQUAL(game.folder.count(Act::Mount), 0U);
    CHECK(game.streamer.isUntouched());
}

TEST(aCarTakesThePlaceOfAnotherOne) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    CHECK(game.hasOwn(game.banshee));
    CHECK(customModel(0).state == State::On);
    CHECK_EQUAL(game.folder.count(Act::Check), 1U);
    CHECK_EQUAL(game.folder.count(Act::Mount), 1U);
    CHECK_EQUAL(game.streamer.order(), 2U);

    const auto &row = game.streamer.row(game.streamer.handleAt(game.banshee[1]));
    CHECK_EQUAL(row.path, "/data/xyralscripts/cars/My Banshee/banshee_mid.pft");
    CHECK_EQUAL(row.magic, 0x38435352U);
    CHECK_EQUAL(row.flags, 0x1f62U);
    CHECK_EQUAL(row.system, 0x3006U);
    CHECK_EQUAL(row.graphics, 0x1002U);
    CHECK_EQUAL(row.size, 0x4010U);
    CHECK_EQUAL(row.changed, (int64_t{1000} + 11'644'473'600) * 10'000'000); /* as Windows counts */
    CHECK(test::logged("putting banshee in"));
}

TEST(everyStepIsInTheLogBeforeIt) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.look();
    switchCustomModel(0, true);
    for (int32_t i = 0; i < aWhile; i++) {
        const uint32_t rows = game.streamer.rowCount();
        game.folder.frames(1);
        if (rows == 0 && game.streamer.rowCount() == 1) {
            CHECK(test::logged("telling the game about /data/xyralscripts/cars/My Banshee/banshee.pft"));
        }
        if (rows != game.streamer.rowCount()) {
            CHECK_EQUAL(game.streamer.rowCount(), rows + 1); /* one in a frame */
        }
        if (game.hasOwn(game.banshee)) {
            CHECK_EQUAL(game.folder.memory, "try car 49200 banshee My Banshee\n");
            return;
        }
        CHECK(game.hasStock(game.banshee)); /* all at once */
    }
    CHECK(false);
}

TEST(aNewCarIsOnlyKnownToWorkOnceItWasSeen) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    game.folder.frames(600);
    CHECK_EQUAL(game.folder.memory, "try car 49200 banshee My Banshee\n");
    CHECK_EQUAL(textOf(0), "On, but it was not seen in the game yet");

    /* Far away first, then near. */
    game.streamer.load(game.banshee[0]);
    game.streamer.load(game.banshee[1]);
    game.folder.frames(400);
    CHECK_EQUAL(game.folder.memory, "try car 49200 banshee My Banshee\n");
    game.streamer.unload(game.banshee[1]);
    game.streamer.load(game.banshee[2]);
    game.folder.frames(250);
    CHECK_EQUAL(game.folder.memory, "try car 49200 banshee My Banshee\n");
    game.folder.frames(60);
    CHECK_EQUAL(game.folder.memory, "on car 49200 banshee My Banshee\n");
    CHECK_EQUAL(textOf(0), "On");
    CHECK(test::logged("banshee works"));
}

/* Nobody has to drive away and come back for it. */
TEST(aCarThatWasOnlySeenNearWorksToo) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    game.streamer.load(game.banshee[2]);
    game.folder.frames(1700);
    CHECK_EQUAL(game.folder.memory, "try car 49200 banshee My Banshee\n");
    game.folder.frames(150);
    CHECK_EQUAL(game.folder.memory, "on car 49200 banshee My Banshee\n");
}

TEST(aCarThatIsGoneTooSoonIsNotKnownToWork) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    game.folder.frames(120);
    game.streamer.load(game.banshee[2]);
    game.folder.frames(60);
    game.streamer.unload(game.banshee[2]);
    game.folder.frames(2000);
    CHECK_EQUAL(game.folder.memory, "try car 49200 banshee My Banshee\n");
}

TEST(waitsWhileSomebodyUsesTheModel) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.streamer.load(game.banshee[0]);
    game.switchOn();
    CHECK(game.hasStock(game.banshee));
    CHECK(customModel(0).state == State::Waiting);
    CHECK_EQUAL(game.streamer.drops, 0);
    CHECK_EQUAL(game.folder.memory, "new car 49200 banshee My Banshee\n"); /* no risk yet */

    /* Nobody uses it any more, but it is on its way again. */
    game.streamer.load(game.banshee[0], false);
    game.streamer.ask(game.banshee[2], true);
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(game.streamer.drops, 0);

    game.streamer.ask(game.banshee[2], false);
    game.folder.frames(aWhile);
    CHECK_EQUAL(game.streamer.drops, 1);
    CHECK(!game.streamer.isLoaded(game.banshee[0]));
    CHECK(game.hasOwn(game.banshee));
}

TEST(aGameThatDoesNotLetGoKeepsItsModel) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.streamer.load(game.banshee[0], false);
    game.streamer.isStubborn = true;
    game.switchOn();
    CHECK(game.hasStock(game.banshee));
    CHECK(customModel(0).state == State::Waiting);
    game.folder.frames(3000);
    CHECK(game.streamer.drops < 30); /* less and less often */
    game.streamer.isStubborn = false;
    game.folder.frames(700);
    CHECK(game.hasOwn(game.banshee));
}

TEST(switchingOffGivesTheGameItsModelBack) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    game.streamer.load(game.banshee[1]);
    CHECK(switchCustomModel(0, false));
    game.folder.frames(aWhile);
    CHECK(game.hasOwn(game.banshee)); /* somebody still drives it */
    CHECK(customModel(0).state == State::Leaving);

    game.streamer.load(game.banshee[1], false);
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(game.folder.memory, "");

    /* The game keeps what it knows about the files, so they are not added again. */
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK(game.hasOwn(game.banshee));
    CHECK_EQUAL(game.streamer.rowCount(), 3U);
    CHECK_EQUAL(game.folder.count(Act::Mount), 1U);
}

TEST(switchingOffWhileItWaitsLeavesTheGameAlone) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.streamer.load(game.banshee[0]);
    game.switchOn();
    CHECK(switchCustomModel(0, false));
    game.folder.frames(aWhile);
    CHECK(customModel(0).state == State::Off);
    game.streamer.unload(game.banshee[0]);
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(game.folder.memory, "");

    /* And before anything was prepared. */
    game.restart();
    game.look();
    CHECK(switchCustomModel(0, true));
    game.folder.frames(4);
    CHECK(switchCustomModel(0, false));
    game.folder.frames(aWhile);
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(game.streamer.drops, 0);
}

TEST(aCarOnItsWayOutCanStay) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    game.streamer.load(game.banshee[1]);
    CHECK(switchCustomModel(0, false));
    game.folder.frames(30);
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK(customModel(0).state == State::On);
    CHECK(game.hasOwn(game.banshee));
}

TEST(onlyOneCarTakesAPlace) {
    Game game;
    game.folder.addCar("A", "banshee");
    game.folder.addCar("B", "banshee");
    game.switchOn();
    const uint32_t first = game.streamer.handleAt(game.banshee[0]);
    CHECK(switchCustomModel(1, true));
    CHECK(customModel(0).state == State::Leaving);
    game.folder.frames(aWhile);
    CHECK(customModel(0).state == State::Off);
    CHECK(customModel(1).state == State::On);
    CHECK(game.hasOwn(game.banshee));
    CHECK(game.streamer.handleAt(game.banshee[0]) != first);

    /* The game's own comes back, and not the one of the other. */
    CHECK(switchCustomModel(1, false));
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
}

TEST(whatWasOnIsOnAgain) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.folder.memory = "on car 49200 banshee My Banshee\n";
    game.restart();
    game.folder.frames(100);
    CHECK(game.folder.acts.empty()); /* the start of the game comes first */
    game.folder.frames(300);
    CHECK(game.hasOwn(game.banshee));
    CHECK_EQUAL(textOf(0), "On");

    /* Other files with the same name have to show that they work. */
    game.folder.sets[0].files[2].size += 16;
    game.streamer.setHandleAt(game.banshee[0], test::FakeStreamer::stockHandle(game.banshee[0]));
    game.streamer.setHandleAt(game.banshee[1], test::FakeStreamer::stockHandle(game.banshee[1]));
    game.streamer.setHandleAt(game.banshee[2], test::FakeStreamer::stockHandle(game.banshee[2]));
    game.restart();
    game.folder.frames(500);
    CHECK(game.hasOwn(game.banshee));
    CHECK_EQUAL(textOf(0), "On, but it was not seen in the game yet");
}

TEST(aCarThatWasNewWhenTheGameClosedStaysOff) {
    Game game;
    game.addCar("coquette");
    game.folder.addCar("My Banshee", "banshee");
    game.folder.addCar("My Coquette", "coquette");
    game.folder.memory = "try car 49200 banshee My Banshee\non car 49200 coquette My Coquette\n";
    game.restart();
    game.folder.frames(400);
    CHECK(game.hasStock(game.banshee));
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "Off, as the game closed while it was new. Switch it on to try again");
    CHECK(customModel(1).state == State::On);
    game.folder.sets.insert(game.folder.sets.begin(), game.folder.sets[1]);
    game.folder.sets[0].pack[0] = 'X';
    game.look(); /* as the page does, which then has other numbers */
    CHECK_EQUAL(textOf(1), "Off, as the game closed while it was new. Switch it on to try again");
    game.folder.sets.erase(game.folder.sets.begin());
    game.look();
    CHECK_EQUAL(game.folder.memory, "on car 49200 coquette My Coquette\n");

    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK(game.hasOwn(game.banshee));
}

TEST(badLinesInTheMemoryDoNoHarm) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.folder.memory = "on car\n\n\r\nnonsense\non car 99999999999999999999999 banshee My Banshee" +
                         std::string(300, 'x') + "\non clothes 49200 banshee My Banshee\non car 1 zentorno X";
    game.restart();
    game.folder.frames(400);
    CHECK_EQUAL(customModelCount(), 1);
    CHECK(customModel(0).state == State::Off);
    CHECK(game.streamer.isUntouched());
}

TEST(savedCarsOfTheGameAreOnlyForATest) {
    Game game;
    game.folder.addCar(ModelBox::savedPack, "banshee");
    game.switchOn();
    CHECK(game.hasOwn(game.banshee));
    for (const uint32_t place : game.banshee) {
        game.streamer.load(place);
    }
    game.folder.frames(400);
    CHECK(game.folder.memory.starts_with("on car"));
    game.restart();
    game.folder.frames(400);
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "");
}

TEST(aNameThatTheGameDoesNotKnow) {
    Game game;
    game.folder.addCar("Other", "zentorno");
    game.switchOn();
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "The game has nothing with this name");
    CHECK_EQUAL(game.folder.memory, "");
    CHECK_EQUAL(game.streamer.rowCount(), 1U);
}

TEST(filesThatCanNotBeUsed) {
    Game game;
    for (int32_t i = 0; i < 11; i++) {
        game.folder.addCar("Pack" + std::to_string(i), "banshee");
        game.folder.sets.back().problem = static_cast<ModelBox::Problem>(i);
        game.folder.sets.back().problemFile = static_cast<uint8_t>(i % 3);
    }
    game.look();
    CHECK(customModel(0).state == State::Off);
    for (int32_t i = 1; i < 11; i++) {
        CHECK(customModel(i).state == State::Refused);
        CHECK(!textOf(i).empty());
        CHECK(!switchCustomModel(i, true));
    }
    CHECK(!switchCustomModel(-1, true));
    CHECK(!switchCustomModel(11, true));
    game.folder.frames(aWhile);
    CHECK_EQUAL(game.folder.count(Act::Check), 0U);
}

TEST(anotherGameStaysAsItIs) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.folder.problems[Act::Check] = "This version of the game has other functions than expected";
    game.switchOn();
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "This version of the game has other functions than expected");
    CHECK_EQUAL(customModelsReport(), "This version of the game has other functions than expected");
    CHECK(game.streamer.isUntouched());
    CHECK_EQUAL(game.folder.count(Act::Mount), 0U);

    /* The data is checked too. */
    game.folder.problems.clear();
    game.streamer.setVersion(FileKind::Fragment, 0x63);
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK_EQUAL(textOf(0), "The game reads another version of these files");
    CHECK_EQUAL(game.folder.count(Act::Mount), 0U);
    CHECK(game.streamer.isUntouched());

    game.streamer.setVersion(FileKind::Fragment, 0x62);
    test::remove(addresses::streamDrop);
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK_EQUAL(textOf(0), "This version of the game is not known well enough for it");
    CHECK(game.streamer.isUntouched());
}

/* A mesh for the PC takes the game down as soon as it is drawn. */
TEST(aCarWithAMeshForThePcStaysOut) {
    Game game;
    const auto cypher = game.addCar("cypher");
    game.folder.addCar("My Banshee", "banshee");
    game.folder.addCar("My Cypher", "cypher");
    game.look();
    game.folder.problems[Act::Look] = "Its triangles are still those for the PC";
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "Its triangles are still those for the PC, which crashes the game. It has to be converted");
    CHECK(game.streamer.isUntouched());
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(game.folder.memory, "");

    /* Another one is not held up by it, and each is only looked at once. */
    game.folder.problems.clear();
    CHECK(switchCustomModel(1, true));
    game.folder.frames(aWhile);
    CHECK(game.hasOwn(cypher));
    CHECK_EQUAL(game.folder.count(Act::Look), 2U);
    CHECK_EQUAL(test::FakeModelFolder::box().number, 1);
}

TEST(theLogSaysWhichFileWasTheLastOne) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    CHECK(!test::logged("the game wants banshee"));
    game.streamer.ask(game.banshee[1], true);
    game.folder.frames(2);
    CHECK(test::logged("the game wants banshee_mid"));
    CHECK(!test::logged("the game has banshee_mid"));
    CHECK(!test::logged("the game wants banshee_hi"));
    game.streamer.ask(game.banshee[1], false);
    game.streamer.load(game.banshee[1]);
    game.folder.frames(2);
    CHECK(test::logged("the game has banshee_mid"));
}

TEST(anotherModLoaderKeepsItsPlace) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.streamer.takeOver();
    game.switchOn();
    CHECK_EQUAL(textOf(0), "Another mod loader already uses the game's files");
    CHECK_EQUAL(game.folder.count(Act::Mount), 0U);
    CHECK(game.hasStock(game.banshee));
}

TEST(oneStrangeThingIsEnoughToChangeNothing) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.streamer.takeOverDisk(); /* only found out last, when the rest was as expected */
    game.switchOn();
    CHECK_EQUAL(textOf(0), "Another mod loader already reads the game's files");
    CHECK_EQUAL(game.folder.count(Act::Mount), 1U);
    CHECK(game.streamer.isUntouched());

    game.restart();
    game.streamer.setRowCount(0x12345678);
    game.switchOn();
    CHECK_EQUAL(textOf(0), "The game keeps its files in another way than expected");
    game.streamer.setRowCount(0);
    CHECK(game.streamer.isUntouched());

    game.restart();
    test::remove(addresses::codeEnd);
    game.switchOn();
    CHECK_EQUAL(textOf(0), "This version of the game is not known well enough for it");
    CHECK(game.streamer.isUntouched());
}

TEST(aPlaceThatChangesWhileItWaitsStaysAsItIs) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.streamer.load(game.banshee[0]);
    game.switchOn();
    constexpr uint32_t others = (9U << 16U) | 1;
    game.streamer.setHandleAt(game.banshee[2], others);
    game.streamer.unload(game.banshee[0]);
    game.folder.frames(aWhile);
    CHECK_EQUAL(textOf(0), "Another mod loader took its place");
    CHECK_EQUAL(game.streamer.handleAt(game.banshee[2]), others);
    CHECK_EQUAL(game.streamer.handleAt(game.banshee[0]), test::FakeStreamer::stockHandle(game.banshee[0]));
    CHECK_EQUAL(game.streamer.handleAt(game.banshee[1]), test::FakeStreamer::stockHandle(game.banshee[1]));
}

TEST(withoutTheFolderNothingIsReplaced) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.folder.problems[Act::Mount] = "The console did not show the folder to the game";
    game.switchOn();
    CHECK_EQUAL(textOf(0), "The console did not show the folder to the game");
    CHECK(game.streamer.isUntouched());
}

TEST(aLoaderThatIsGone) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.look();
    game.folder.isGone = true;
    CHECK(switchCustomModel(0, true));
    game.folder.frames(1000);
    CHECK(game.streamer.isUntouched());
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "The loader does not answer. Start the game and the menu again");

    saveStockModel(CustomModel::Kind::Car, "banshee");
    game.folder.frames(1000);
    CHECK(game.streamer.isUntouched());
}

TEST(nothingGoesInThatIsNotRemembered) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.folder.problems[Act::Remember] = "The list of what is on could not be saved";
    game.switchOn();
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK(customModel(0).state == State::Off);
    CHECK_EQUAL(textOf(0), "What is on can not be saved, so nothing is switched on");
}

TEST(filesThatChangeWhileTheyAreInUse) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    test::FakeModelFolder::box().wasTouched[0] = 1;
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(textOf(0), "Its files changed. Switch it on again");

    /* The game gets to know what is different. */
    game.folder.sets[0].files[0].size = 0x5010;
    game.folder.sets[0].files[0].system = 0x4006;
    game.switchOn();
    CHECK(game.hasOwn(game.banshee));
    CHECK_EQUAL(game.streamer.rowCount(), 3U);
    CHECK_EQUAL(game.streamer.row(game.streamer.handleAt(game.banshee[0])).system, 0x4006U);

    /* Another look finds out by itself. */
    game.folder.sets[0].files[1].changed = 2000;
    game.look();
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(textOf(0), "Its files changed. Switch it on again");

    /* And files that are gone. */
    game.switchOn();
    CHECK(game.hasOwn(game.banshee));
    game.folder.sets.clear();
    game.look();
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(game.folder.memory, "");
}

/* Nobody looked at the folder since. */
TEST(filesThatChangedBeforeTheyAreSwitchedOn) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.look();
    game.folder.sets[0].files[2].size += 0x1000;
    game.folder.sets[0].files[2].system += 0x1000;
    CHECK(switchCustomModel(0, true));
    CHECK(!switchCustomModel(0, false)); /* not before the next list */
    game.folder.frames(aWhile);
    CHECK_EQUAL(textOf(0), "Its files changed. Switch it on again");
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(game.streamer.rowCount(), 0U);
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    CHECK_EQUAL(game.streamer.row(game.streamer.handleAt(game.banshee[2])).system, 0x4006U);

    /* While it waits. */
    CHECK(switchCustomModel(0, false));
    game.folder.frames(aWhile);
    game.streamer.load(game.banshee[0]);
    CHECK(switchCustomModel(0, true));
    game.folder.frames(aWhile);
    test::FakeModelFolder::box().wasTouched[0] = 1;
    game.folder.frames(5);
    game.streamer.unload(game.banshee[0]);
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee));
    CHECK_EQUAL(textOf(0), "Its files changed. Switch it on again");
}

TEST(theGameOrSomebodyElsePutsAnotherModelBack) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    for (int32_t i = 0; i < 3; i++) {
        game.streamer.setHandleAt(game.banshee[1], test::FakeStreamer::stockHandle(game.banshee[1]));
        game.folder.frames(aWhile);
        CHECK(game.hasOwn(game.banshee));
    }
    game.streamer.setHandleAt(game.banshee[1], test::FakeStreamer::stockHandle(game.banshee[1]));
    game.folder.frames(aWhile);
    CHECK(game.hasStock(game.banshee)); /* it gave up */
    CHECK_EQUAL(textOf(0), "Another mod loader took its place");

    game.switchOn();
    constexpr uint32_t others = (9U << 16U) | 1;
    game.streamer.setHandleAt(game.banshee[2], others);
    game.folder.frames(aWhile);
    CHECK_EQUAL(game.streamer.handleAt(game.banshee[2]), others); /* not ours to change */
    CHECK_EQUAL(game.streamer.handleAt(game.banshee[0]), test::FakeStreamer::stockHandle(game.banshee[0]));
}

TEST(onlyCheckingChangesNothing) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    checkForCustomModels();
    game.folder.frames(aWhile);
    CHECK_EQUAL(customModelsReport(), "All is as expected: models can be switched on");
    CHECK_EQUAL(game.folder.count(Act::Check), 1U);
    CHECK_EQUAL(game.folder.count(Act::Mount), 0U);
    CHECK(game.streamer.isUntouched());
    CHECK(test::logged("kind 3 has version 98"));

    /* Also while one is on. */
    game.switchOn();
    checkForCustomModels();
    game.folder.frames(aWhile);
    CHECK_EQUAL(customModelsReport(), "All is as expected: models can be switched on");
    CHECK(customModel(0).state == State::On);
}

TEST(clothesWithAndWithoutTheNearModel) {
    Game game;
    const uint32_t vest = game.streamer.addStock(FileKind::Drawable, "vest_000_full", {});
    const uint32_t near = game.streamer.addStock(FileKind::DrawableSet, "vest_000_full+hi", {});
    const uint32_t cap = game.streamer.addStock(FileKind::Drawable, "cap_000_full", {});
    game.folder.addClothes("My Vest", "vest_000_full");
    std::string capHash = "0x0000000000000000";
    for (size_t i = 0; i < 16; i++) {
        capHash[17 - i] = "0123456789abcdef"[(hashOf("cap_000_full") >> (i * 4)) & 0xfU];
    }
    game.folder.addClothes("My Cap", capHash, false);
    game.switchOn();
    CHECK(switchCustomModel(1, true));
    game.folder.frames(aWhile);
    CHECK(customModel(0).state == State::On);
    CHECK(customModel(1).state == State::On);
    CHECK(game.streamer.handleAt(vest) < 0x10000);
    CHECK(game.streamer.handleAt(near) < 0x10000);
    CHECK(game.streamer.handleAt(cap) < 0x10000);
}

TEST(manyCarsAtOnce) {
    Game game;
    std::vector<std::array<uint32_t, 3>> cars;
    for (int32_t i = 0; i < 330; i++) {
        const std::string name = "car" + std::to_string(i);
        cars.push_back(game.addCar(name));
        game.folder.addCar("Pack", name);
        game.folder.memory += "on car 49200 " + name + " Pack\n";
    }
    game.restart();
    game.folder.frames(6000);
    for (const auto &car : cars) {
        CHECK(game.hasOwn(car));
    }
    switchCustomModelsOff();
    game.folder.frames(3000);
    for (const auto &car : cars) {
        CHECK(game.hasStock(car));
    }
    CHECK_EQUAL(game.folder.memory, "");
}

/* --- Saving what the game has ------------------------------------------------------------------ */

TEST(savesTheFilesOfAStockCar) {
    Game game;
    const auto big = test::FakeStreamer::makeFile(FileKind::Fragment, 0x60000, 0x20000, 9);
    const auto other = test::FakeStreamer::makeFile(FileKind::Fragment, 0x1000, 0x4000, 8);
    game.streamer.addStock(FileKind::Fragment, "tempesta", other);
    game.streamer.addStock(FileKind::Fragment, "tempesta_mid", other, false);
    game.streamer.addStock(FileKind::Fragment, "tempesta_hi", big);
    saveStockModel(CustomModel::Kind::Car, "tempesta");
    CHECK(isSavingStockModel());
    game.folder.frames(aWhile);
    CHECK(!isSavingStockModel());
    CHECK_EQUAL(stockModelReport(), "Saved 3 files of tempesta");
    CHECK(game.folder.exported["tempesta.pft"] == other);
    CHECK(game.folder.exported["tempesta_mid.pft"] == other);
    CHECK(game.folder.exported["tempesta_hi.pft"] == big);
    CHECK_EQUAL(game.folder.count(Act::Mount), 0U);
    CHECK(game.streamer.isUntouched());
}

TEST(savesTheStockCarWhileAnotherOneIsIn) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    saveStockModel(CustomModel::Kind::Car, "banshee");
    game.folder.frames(aWhile);
    CHECK(game.folder.exported["banshee.pft"] == test::FakeStreamer::makeFile(FileKind::Fragment));
    CHECK(game.hasOwn(game.banshee));
}

TEST(saysWhatCanNotBeSaved) {
    Game game;
    saveStockModel(CustomModel::Kind::Car, "zentorno");
    game.folder.frames(aWhile);
    CHECK_EQUAL(stockModelReport(), "The game has no model with this name");

    game.streamer.isArchiveBroken = true;
    saveStockModel(CustomModel::Kind::Car, "banshee");
    game.folder.frames(aWhile);
    CHECK_EQUAL(stockModelReport(), "The game's archive can not be read");
    game.streamer.isArchiveBroken = false;

    auto packed = test::FakeStreamer::makeFile(FileKind::Fragment);
    packed.resize(0x800);
    game.streamer.addStock(FileKind::Fragment, "emerus", packed);
    saveStockModel(CustomModel::Kind::Car, "emerus");
    game.folder.frames(aWhile);
    CHECK_EQUAL(stockModelReport(), "The game keeps this file packed");

    game.folder.problems[Act::Save] = "The file could not be saved. Is the console full?";
    saveStockModel(CustomModel::Kind::Car, "banshee");
    game.folder.frames(aWhile);
    CHECK_EQUAL(stockModelReport(), "The file could not be saved. Is the console full?");

    game.folder.problems[Act::Check] = "This version of the game has other functions than expected";
    game.restart();
    saveStockModel(CustomModel::Kind::Car, "banshee");
    game.folder.frames(aWhile);
    CHECK_EQUAL(stockModelReport(), "This version of the game has other functions than expected");
    CHECK(!isSavingStockModel());
}

/* Somebody knows the hash of a piece, and the piece knows its name. */
TEST(savesClothesByTheirHash) {
    Game game;
    auto vest = test::FakeStreamer::makeFile(FileKind::Drawable);
    constexpr uint64_t name = 0x50000200;
    constexpr size_t head = 16;
    std::memcpy(vest.data() + head + 0xc0, &name, sizeof name);
    std::memcpy(vest.data() + head + 0x200, "vest_000_full.#dr", 18);
    const auto near = test::FakeStreamer::makeFile(FileKind::DrawableSet, 0x1000, 0, 5);
    game.streamer.addStock(FileKind::Drawable, "vest_000_full", vest);
    game.streamer.addStock(FileKind::DrawableSet, "vest_000_full+hi", near);
    char hash[24];
    TextWriter out(hash);
    out.append("0x");
    for (int32_t i = 15; i >= 0; i--) {
        out.append("0123456789abcdef"[(hashOf("vest_000_full") >> (i * 4)) & 0xfU]);
    }
    saveStockModel(CustomModel::Kind::Clothes, hash);
    game.folder.frames(aWhile);
    CHECK_EQUAL(stockModelReport(), "Saved 2 files of vest_000_full");
    CHECK(game.folder.exported[std::string(hash) + ".pdr"] == vest ||
          game.folder.exported["vest_000_full.pdr"] == vest);
    CHECK(game.folder.exported["vest_000_full+hi.pdd"] == near);
}

/* --- Reading ------------------------------------------------------------------------------------- */

TEST(readsUntilAllOfAFileIsThere) {
    Game game;
    game.folder.addCar("My Banshee", "banshee");
    game.switchOn();
    const std::string path = "/data/xyralscripts/cars/My Banshee/banshee.pft";
    std::vector<uint8_t> body(0x4000);
    constexpr auto busy = static_cast<int32_t>(0x80020010);
    constexpr auto broken = static_cast<int32_t>(0x80020013);
    game.streamer.nextReads = {busy, busy, 0x1000, 0x10, busy, 0x800};
    CHECK_EQUAL(game.streamer.readBody(path, body), 0x4000);
    CHECK(std::ranges::equal(body, std::span(game.streamer.disk[path]).subspan(16)));

    /* The same error above zero, and for a quarter of a second. */
    game.streamer.nextReads.assign(250, int64_t{0x80020010});
    game.streamer.nextReads.insert(game.streamer.nextReads.begin(), 0x1000);
    std::ranges::fill(body, 0);
    CHECK_EQUAL(game.streamer.readBody(path, body), 0x4000);
    CHECK(std::ranges::equal(body, std::span(game.streamer.disk[path]).subspan(16)));
    CHECK(test::logged("models: the game reads 16384 bytes to "));
    CHECK(test::logged("failures 250 (0x80020010)"));

    game.streamer.nextReads = {broken};
    CHECK_EQUAL(game.streamer.readBody(path, body), broken);
    CHECK(game.streamer.readBody("/data/gone.pft", body) < 0);

    /* More than there is. */
    body.resize(0x5000);
    CHECK_EQUAL(game.streamer.readBody(path, body), 0x4000);

    /* Without memory in time it goes on after a while. */
    game.streamer.batchesBegun = 5;
    body.resize(0x4000);
    CHECK_EQUAL(game.streamer.readBody(path, body), 0x4000);

    /* A body that is not one of the game comes as it is. */
    game.streamer.batchesDone = 5;
    std::ranges::fill(game.streamer.disk[path], 0);
    CHECK_EQUAL(game.streamer.readBody(path, body), 0x4000);
}
