#include "check.hpp"
#include "fake_files.hpp"
#include "fake_keyboard.hpp"
#include "fake_picture.hpp"
#include "recorded.hpp"

#include "misc/film_look_file.hpp"
#include "misc/film_looks.hpp"
#include "misc/misc.hpp"
#include "misc/ready_looks.hpp"
#include "misc/screen_effects.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <set>
#include <string>

/* Film Looks: choosing one, comparing, and the files. */

using namespace ol;

namespace {

using ScreenEffect = test::Recorded<menu::natives::screenEffect>;
using ScreenEffectStrength = test::Recorded<menu::natives::screenEffectStrength>;
using ScreenEffectClear = test::Recorded<menu::natives::screenEffectClear>;

constexpr uint32_t nightVisionEffect = 0x8655eac1;
constexpr uint32_t drunkEffect = 0x926b7772;
constexpr char filterName[] = "PhotoMode FilterSpecial05";
constexpr uint32_t filter = textKeyOf("PhotoMode_FilterSpecial05");
constexpr uint32_t redPlace = FakeChange::colours + 0x8;
constexpr uint32_t bluePlace = FakeChange::colours + 0xa;
constexpr uint32_t strengthPlace = FakeChange::colours + 0x13;

void start(const char *settings = "") {
    test::start(settings);
    FakeEditor::use();
    FakeChange::use();
    fake::Keyboard::use();
    ScreenEffect::use();
    ScreenEffectStrength::use();
    ScreenEffectClear::use();
    test::putRest(needs<effectNeeds, menu::natives::pedDrunk>);
    FakeFiles::clear();
    test::frame();
}

void openLooks(const char *settings = "") {
    start(settings);
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Film Looks"));
}

void closeMenu() {
    while (isMenuOpen()) {
        test::press(buttons::circle);
    }
    test::frames(2);
}

bool isSaved(const std::string &line) {
    return ("\n" + test::game.saved).find("\n" + line + "\n") != std::string::npos;
}

void openFiles() {
    CHECK(test::choose("My film looks"));
    FakeFiles::frames(5);
}

void openFile(const char *label) {
    CHECK(test::choose(label));
    FakeFiles::frames(5);
}

FilmLookFile read(const std::string &text) {
    return readFilmLook({text.data(), static_cast<int32_t>(text.size())});
}

std::string write(const FilmLookFile &file) {
    char text[2048];
    TextWriter out(text);
    writeFilmLook(file, out);
    CHECK(!out.isFull());
    return out.text();
}

bool isWithin(const FilmLook &look) {
    for (const LookNumber &each : lookNumbers) {
        const int32_t number = look.*each.number;
        if (number < each.range->min || number > each.range->max) {
            return false;
        }
    }
    return true;
}

} // namespace

/* --- The ready looks --------------------------------------------------------------------------- */

TEST(theReadyLooksAreFine) {
    start();
    std::set<std::string> names;
    std::set<std::string> rows;
    for (const Item &item : filmLooksPage.items) {
        rows.insert(item.label());
    }
    for (const ReadyLook *const ready : readyLooks::all) {
        CHECK(names.insert(ready->name).second);
        CHECK(rows.contains(ready->name));
        CHECK(isWithin(ready->look));
        for (const LookNumber &each : lookNumbers) {
            CHECK_EQUAL((ready->look.*each.number - each.range->min) % each.range->step, 0);
        }
        int32_t same = 0;
        for (const ReadyLook *const other : readyLooks::all) {
            same += other->look == ready->look ? 1 : 0;
        }
        CHECK_EQUAL(same, 1);
        CHECK(ready->look != FilmLook{});
    }
    CHECK_EQUAL(names.size(), 20U);
}

TEST(choosesALook) {
    openLooks();
    CHECK(test::shows("Off"));
    CHECK(test::choose("Night Drive"));
    test::frame();
    const FilmLook &look = readyLooks::nightDrive.look;
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), static_cast<float>(look.contrast) / 100.0F);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::shadows), static_cast<float>(look.shadows - 50) / 50.0F);
    CHECK_EQUAL(FakeChange::valueOf(redPlace), static_cast<float>(look.red) / 100.0F);
    CHECK_EQUAL(FakeChange::valueOf(bluePlace), static_cast<float>(look.blue) / 100.0F);

    CHECK(test::choose("Noir"));
    test::frame();
    CHECK_EQUAL(FakeChange::valueOf(strengthPlace), 0.0F);
    CHECK(test::select("Look"));
    CHECK(!test::shows("Noir, changed"));

    CHECK(test::choose("No look"));
    test::frame();
    CHECK(FakeEditor::on.empty());
    CHECK_EQUAL(FakeChange::shown, 0U);
    CHECK(test::select("Look"));
    CHECK(test::shows("Off"));
}

TEST(keepsALookInTheSettings) {
    openLooks();
    CHECK(test::choose("Clean"));
    CHECK(test::select("Strength"));
    test::press(buttons::padLeft);
    closeMenu();
    CHECK(isSaved("film_look=Clean"));
    CHECK(isSaved("film_look_strength=95"));
    CHECK(isSaved("film_look_no_vignette=1"));
    CHECK(isSaved("effect_contrast=8"));

    const std::string saved = test::game.saved;
    openLooks(saved.c_str());
    CHECK(picture::look == readyLooks::clean.look);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.08F);
    CHECK(test::select("Look"));
    CHECK(test::shows("Clean"));
    CHECK(!test::shows(", changed"));
}

TEST(changesNothingAtFirst) {
    start();
    test::frames(40);
    CHECK_EQUAL(picture::strength, 100);
    CHECK(FakeEditor::on.empty());
    CHECK_EQUAL(FakeChange::shown, 0U);
    CHECK_EQUAL(ScreenEffect::count, 0);
}

/* Someone who had only the sliders keeps them. */
TEST(keepsTheSlidersOfEarlierVersions) {
    openLooks("effect_exposure=20\ncolour_look=2\ncolour_red=120\nno_vignette=1");
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::exposure), 0.2F);
    CHECK_EQUAL(FakeChange::valueOf(redPlace), 1.15F * 1.2F);
    CHECK_EQUAL(FakeChange::valueOf(strengthPlace), 0.0F);
    CHECK(test::shows("Your own"));
    CHECK(test::shows("100%"));

    /* A look takes the place of the row on the Colours page too. */
    CHECK(test::choose("Golden Hour"));
    test::frame();
    CHECK_EQUAL(FakeChange::valueOf(redPlace), 1.1F);
    CHECK_EQUAL(FakeChange::valueOf(strengthPlace), -1.0F);

    /* And all of it comes back. */
    CHECK(test::choose("Undo"));
    test::frame();
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::exposure), 0.2F);
    CHECK_EQUAL(FakeChange::valueOf(redPlace), 1.38F);
    CHECK_EQUAL(FakeChange::valueOf(strengthPlace), 0.0F);
    CHECK(test::choose("Undo"));
    test::frame();
    CHECK_EQUAL(FakeChange::valueOf(redPlace), 1.1F);
}

TEST(undoNeedsALook) {
    openLooks();
    CHECK(test::choose("Undo"));
    CHECK_EQUAL(test::game.help, "You have not chosen a look yet.");
    CHECK(picture::look == FilmLook{});
}

TEST(showsSoMuchOfIt) {
    openLooks();
    CHECK(test::choose("Neon Rush"));
    CHECK(test::select("Strength"));
    for (int32_t i = 0; i < 10; i++) {
        test::press(buttons::padLeft);
    }
    test::frame();
    CHECK_EQUAL(picture::strength, 50);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.11F);
    CHECK_EQUAL(FakeChange::valueOf(redPlace), 1.075F);
    CHECK(picture::look == readyLooks::neonRush.look); /* the sliders stay where they are */

    for (int32_t i = 0; i < 11; i++) {
        test::press(buttons::padLeft);
    }
    test::frame();
    CHECK_EQUAL(picture::strength, 0);
    CHECK(FakeEditor::on.empty());
    CHECK_EQUAL(FakeChange::shown, 0U);

    CHECK(test::choose("Storm")); /* which one would not see */
    CHECK_EQUAL(picture::strength, 100);
}

TEST(mixesInWholeNumbers) {
    CHECK_EQUAL(mixed(-7, lookRanges::fromMiddle, 50), -4);
    CHECK_EQUAL(mixed(7, lookRanges::fromMiddle, 50), 4);
    CHECK_EQUAL(mixed(30, lookRanges::fromHalf, 25), 45);
    CHECK_EQUAL(mixed(200, lookRanges::percent, 100), 200);
    CHECK(mixed(readyLooks::heat.look, 100) == readyLooks::heat.look);
    CHECK(mixed(readyLooks::clean.look, 0) == FilmLook{});
    CHECK(mixed(FilmLook{}, 50) == FilmLook{});
}

TEST(tellsThatTheLookWasChanged) {
    openLooks();
    CHECK(test::choose("Night Drive"));
    CHECK(test::choose("Change it"));
    CHECK(test::select("Exposure"));
    test::press(buttons::padRight);
    test::press(buttons::circle);
    CHECK(test::select("Look"));
    CHECK(test::shows("Night Drive, changed"));
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::exposure), 0.1F);

    CHECK(test::choose("Change it"));
    CHECK(test::select("Exposure"));
    test::press(buttons::padLeft);
    test::press(buttons::circle);
    CHECK(test::select("Look"));
    CHECK(!test::shows("changed"));

    /* The row on the Colours page is on top of the look. */
    CHECK(test::choose("Change it"));
    CHECK(test::choose("Colours"));
    CHECK(test::select("Look"));
    test::press(buttons::padRight);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::select("Look"));
    CHECK(test::shows("Night Drive, changed"));
}

TEST(mixesTwoLooks) {
    openLooks();
    for (int32_t i = 0; i < 200; i++) {
        CHECK(test::choose("Surprise me"));
        CHECK(isWithin(picture::look));
        CHECK(picture::look != FilmLook{});
    }
    CHECK(test::select("Look"));
    CHECK(test::shows(" + "));
    CHECK(!test::shows("changed"));
}

/* --- Comparing --------------------------------------------------------------------------------- */

TEST(comparesWhileTheButtonIsHeld) {
    openLooks();
    CHECK(test::choose("Night Drive"));
    test::frame();
    const FilmLook chosen = picture::look;
    CHECK_EQUAL(test::frame(buttons::touchpad) & buttons::touchpad, buttons::touchpad);
    test::frame(buttons::touchpad);
    CHECK(FakeEditor::on.empty());
    CHECK_EQUAL(FakeChange::shown, 0U);
    CHECK(picture::look == chosen);

    /* It goes on over the next rows. */
    test::frame(buttons::touchpad | buttons::padDown);
    test::frame(buttons::touchpad);
    CHECK(FakeEditor::on.empty());
    test::frames(2);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.22F);
    CHECK_EQUAL(FakeChange::shown, 1U);
}

/* The picture comes back at once, and the game does not see the button before it was let go. */
TEST(comparingEndsWithThePage) {
    openLooks();
    CHECK(test::choose("Night Drive"));
    test::frame(buttons::touchpad);
    test::frame(buttons::touchpad);
    CHECK(FakeEditor::on.empty());
    test::frame(buttons::touchpad | buttons::circle);
    test::frame(buttons::touchpad);
    CHECK_EQUAL(test::frame(buttons::touchpad) & buttons::touchpad, buttons::touchpad);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.22F);
    while (isMenuOpen()) {
        test::frame(buttons::touchpad | buttons::circle);
        test::frame(buttons::touchpad);
    }
    CHECK_EQUAL(test::frame(buttons::touchpad) & buttons::touchpad, buttons::touchpad);
    test::frames(2);
    test::frame(buttons::touchpad);
    CHECK_EQUAL(test::frame(buttons::touchpad) & buttons::touchpad, 0U);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.22F);
}

TEST(comparesOnThePagesWithTheSliders) {
    openLooks();
    CHECK(test::choose("Night Drive"));
    CHECK(test::choose("Change it"));
    const auto compare = [] {
        test::frame(buttons::touchpad);
        test::frame(buttons::touchpad);
        CHECK(FakeEditor::on.empty());
        test::frames(2);
        CHECK(!FakeEditor::on.empty());
    };
    compare();
    CHECK(test::choose("Colours"));
    compare();
}

/* --- With what else changes the picture --------------------------------------------------------- */

TEST(aFilterComesAfterTheOtherEffects) {
    start("effect_contrast=20\nfilm_look_filter_strength=40");
    picture::look.filter = filter;
    test::frames(2);
    CHECK_EQUAL(ScreenEffect::args[0].u, filter);
    CHECK_EQUAL(ScreenEffectStrength::args[0].f, 0.4F);

    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Screen Effects"));
    CHECK(test::choose("Drunk mode"));
    test::frame();
    CHECK_EQUAL(ScreenEffect::args[0].u, drunkEffect);
    CHECK(test::choose("Night vision"));
    test::frame();
    CHECK_EQUAL(ScreenEffect::args[0].u, nightVisionEffect);
    CHECK_EQUAL(ScreenEffectStrength::args[0].f, 1.0F);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.2F); /* the sliders stay */

    /* A look that is chosen meanwhile waits for its turn. */
    test::press(buttons::circle);
    CHECK(test::choose("Film Looks"));
    CHECK(test::choose("Heat"));
    test::frame();
    CHECK_EQUAL(ScreenEffect::args[0].u, nightVisionEffect);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.14F);
    CHECK(test::choose("Undo"));
    test::press(buttons::circle);
    CHECK(test::choose("Screen Effects"));
    CHECK(test::choose("Night vision"));
    CHECK(test::choose("Drunk mode"));
    test::frame();
    CHECK_EQUAL(ScreenEffect::args[0].u, filter);

    ScreenEffectClear::use();
    CHECK(test::choose("Stop screen effect"));
    test::frame();
    CHECK_EQUAL(ScreenEffectClear::count, 1);
    CHECK_EQUAL(picture::look.filter, 0U);
    test::press(buttons::circle);
    CHECK(test::choose("Film Looks"));
    CHECK(test::choose("Change it"));
    CHECK(test::choose("Reset defaults"));
    test::press(buttons::circle);
    CHECK(test::select("Look"));
    CHECK(test::shows("Off")); /* its strength alone is nothing */
}

TEST(theFilterOfALookIsSaved) {
    start();
    picture::look.filter = filter;
    test::openMenu();
    closeMenu();
    const std::string saved = test::game.saved;
    start(saved.c_str());
    CHECK_EQUAL(picture::look.filter, filter);
}

/* The switches on the Clean Picture page say what the player wants, also after a look. */
TEST(theVignetteOfALookCanComeBack) {
    constexpr uint64_t others = 2;
    openLooks();
    test::put(menu::values::pictureVignette, 700);
    test::put(menu::values::pictureBorrowed, 701);
    CHECK(test::choose("Clean"));
    test::frame();
    CHECK_EQUAL(FakeChange::shown & others, others);
    test::frame(buttons::touchpad);
    test::frame(buttons::touchpad);
    CHECK_EQUAL(FakeChange::shown & others, 0U);
    test::frames(2);
    CHECK_EQUAL(FakeChange::shown & others, others);

    test::press(buttons::circle);
    CHECK(test::choose("Clean Picture"));
    CHECK(test::choose("No vignette"));
    test::frame();
    CHECK_EQUAL(FakeChange::shown & others, others);
    CHECK(test::choose("No vignette"));
    test::frame();
    CHECK_EQUAL(FakeChange::shown & others, 0U);
}

/* --- The text of a file ------------------------------------------------------------------------- */

TEST(readsWhatItWrote) {
    std::mt19937 random(7);
    for (int32_t i = 0; i < 300; i++) {
        FilmLookFile file;
        for (const LookNumber &each : lookNumbers) {
            file.look.*each.number = std::uniform_int_distribution<int32_t>(each.range->min, each.range->max)(random);
        }
        file.look.noVignette = random() % 2 == 0;
        file.look.noDarkEdges = random() % 2 == 0;
        if (random() % 2 == 0) {
            file.look.filter = filter;
            file.look.filterStrength = static_cast<int32_t>(random() % 101);
        }
        copyText(file.name, "Look #2; the \"best\" = mine");
        copyText(file.author, "Zo\xC3\xAB");
        const FilmLookFile again = read(write(file));
        CHECK(again.look == file.look);
        CHECK_EQUAL(again.name, file.name);
        CHECK_EQUAL(again.author, file.author);
        CHECK_EQUAL(again.skipped, 0);
    }
}

TEST(readsWhatPeopleWrite) {
    const FilmLookFile file = read("\xEF\xBB\xBF[look]\r\n"
                                   "  Name =  My   look \r\n"
                                   "; a note\r\n"
                                   "# another = one\r\n"
                                   "CONTRAST=12.6 ; strong\r\n"
                                   "blue = 9999\r\n"
                                   "exposure = -5000\r\n"
                                   "gamma = 50%\r\n"
                                   "tint = nan\r\n"
                                   "fog = 3\r\n"
                                   "just some words\r\n"
                                   "Vignette = OFF\r\n"
                                   "dark_edges = maybe\r\n"
                                   "filter = photomode filterspecial05 # nice\r\n"
                                   "filter_strength = 30");
    CHECK_EQUAL(file.name, "My   look");
    CHECK_EQUAL(file.look.contrast, 13);
    CHECK_EQUAL(file.look.blue, 200);
    CHECK_EQUAL(file.look.exposure, -100);
    CHECK_EQUAL(file.look.gamma, 50);
    CHECK_EQUAL(file.look.tint, 0);
    CHECK(file.look.noVignette);
    CHECK(!file.look.noDarkEdges);
    CHECK_EQUAL(file.look.filter, filter);
    CHECK_EQUAL(file.look.filterStrength, 30);
    CHECK_EQUAL(file.used, 6);
    CHECK_EQUAL(file.skipped, 5);
    CHECK_EQUAL(read("filter = Something else\nfilter_strength = 30").look.filterStrength, 100);
}

TEST(brokenFilesDoNoHarm) {
    for (const char *const text : {"", "\n\n\n", "=", "= =", "\xEF\xBB\xBF", "[look", "name = only a name", "contrast",
                                   "contrast =", "contrast = -", "contrast = 1e3", "c\0o\0n\0", "; contrast = 5"}) {
        CHECK_EQUAL(read(text).used, 0);
        CHECK(read(text).look == FilmLook{});
    }
    CHECK_EQUAL(read("contrast = " + std::string(5000, '9')).look.contrast, 100);
    CHECK_EQUAL(textLength(read("red=1\nname = " + std::string(5000, 'x')).name), 40U);

    std::mt19937 random(11);
    const std::string letters = "contrast=\n\r;#[]-.0159 \t\xC3\xEF\xFF";
    for (int32_t i = 0; i < 3000; i++) {
        std::string text;
        for (uint32_t length = random() % 80; length > 0; length--) {
            text += random() % 8 == 0 ? static_cast<char>(random()) : letters[random() % letters.size()];
        }
        text += random() % 2 == 0 ? "\ncontrast = " + text : "";
        CHECK(isWithin(read(text).look));
    }
}

TEST(namesHaveNothingThatTheGameWouldUse) {
    const auto nameOf = [](const std::string &name) { return std::string(read("red = 1\nname = " + name).name); };
    CHECK_EQUAL(nameOf("~r~Red <b>"), "-r-Red -b-");
    CHECK_EQUAL(nameOf("\xC9t\xE9"), "?t?"); /* from a PC that does not write UTF-8 */
    CHECK_EQUAL(nameOf("\xC3\x89t\xC3\xA9 \xF0\x9F\x8C\xB4"), "\xC3\x89t\xC3\xA9 \xF0\x9F\x8C\xB4");
    CHECK_EQUAL(nameOf("half \xE2\x82"), "half ??");
    std::string umlauts;
    for (int32_t i = 0; i < 60; i++) {
        umlauts += "\xC3\xBC";
    }
    CHECK_EQUAL(nameOf(umlauts), umlauts.substr(0, 40));
    CHECK_EQUAL(nameOf("x" + umlauts), "x" + umlauts.substr(0, 38));
}

/* Those that come with the source. */
TEST(readsTheExamples) {
    int32_t examples = 0;
    for (const auto &entry : std::filesystem::directory_iterator("menu/docs/looks")) {
        std::ifstream stream(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(stream), {}};
        const FilmLookFile file = read(text);
        CHECK_EQUAL(entry.path().extension().string(), ".ini");
        CHECK_EQUAL(entry.path().stem().string(), file.name);
        CHECK_EQUAL(file.skipped, 0);
        CHECK(file.used > 0);
        CHECK(file.look != FilmLook{});
        examples++;
    }
    CHECK_EQUAL(examples, 4);
}

/* --- The page with the files --------------------------------------------------------------------- */

TEST(usesALookFromAFile) {
    openLooks();
    FakeFiles::looks()["Swamp.ini"] = "name = Toxic Swamp\nauthor = Somebody\ngreen = 130\ncontrast = 10";
    FakeFiles::looks()["No name.ini"] = "grain = 20\nsmell = 5";
    openFiles();
    openFile("Swamp");
    CHECK_EQUAL(test::game.help, "Toxic Swamp by Somebody");
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.1F);
    CHECK(test::select("Look"));
    CHECK(test::shows("Toxic Swamp"));

    openFile("No name");
    CHECK_EQUAL(test::game.help, "No name~n~Lines that make no sense here: 1");
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.0F);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::grain), 0.2F);
}

TEST(leavesThePictureAloneWhenAFileIsWrong) {
    openLooks();
    CHECK(test::choose("Storm"));
    FakeFiles::looks()["Empty.ini"] = "";
    FakeFiles::looks()["Huge.ini"] = "contrast = 5\n" + std::string(3 << 20, ';');
    FakeFiles::looks()["Settings.ini"] = "[video]\nwidth = 3840";
    FakeFiles::looks()["Gone.ini"] = "contrast = 5";
    openFiles();
    FakeFiles::looks().erase("Gone.ini");
    for (const char *const label : {"Empty", "Huge", "Settings"}) {
        openFile(label);
        CHECK_EQUAL(test::game.help, "This file is not a film look.");
    }
    openFile("Gone");
    CHECK_EQUAL(test::game.help, "The file could not be read.");
    CHECK(picture::look == readyLooks::storm.look);
}

TEST(listsOddNamesAndManyFiles) {
    openLooks();
    openFiles();
    CHECK(test::shows("No looks yet"));
    FakeFiles::looks()["<b>~r~ & \xC3\xA9 #1.ini"] = "contrast = 5";
    FakeFiles::looks()[std::string(59, 'w') + ".ini"] = "contrast = 6";
    CHECK(test::choose("Look for new files"));
    FakeFiles::frames(5);
    openFile("<b>~r~ & \xC3\xA9 #1");
    CHECK_EQUAL(picture::look.contrast, 5);
    CHECK_EQUAL(test::game.help, "-b--r- & \xC3\xA9 #1");
    openFile(std::string(59, 'w').c_str());
    CHECK_EQUAL(picture::look.contrast, 6);

    for (int32_t i = 0; i < 126; i++) { /* the loader lists no more than 128 */
        FakeFiles::looks()["a" + std::to_string(1000 + i) + ".ini"] = "contrast = 7";
    }
    CHECK(test::choose("Look for new files"));
    FakeFiles::frames(5);
    CHECK(test::select("Only the first"));
    CHECK(test::shows("128 files are here"));
    openFile("a1125");
    CHECK_EQUAL(picture::look.contrast, 7);
}

/* --- Saving -------------------------------------------------------------------------------------- */

namespace {

void saveAs(const char *name) {
    CHECK(test::choose("Save as my own look"));
    fake::Keyboard::confirm(name);
    FakeFiles::frames(8);
}

} // namespace

TEST(savesWhatThePlayerSees) {
    openLooks("colour_look=1\nno_dark_edges=1\neffect_contrast=40\nfilm_look_strength=50");
    saveAs("  Mine  ");
    CHECK_EQUAL(test::game.help, "Saved in the looks folder.");
    const FilmLookFile file = read(FakeFiles::looks().at("Mine.ini"));
    CHECK_EQUAL(file.name, "Mine");
    CHECK_EQUAL(file.look.contrast, 20);
    CHECK_EQUAL(file.look.colour, 50);
    CHECK(file.look.noDarkEdges);
    CHECK_EQUAL(file.skipped, 0);

    /* It is the look from now on, and looks the same. */
    CHECK_EQUAL(picture::strength, 100);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.2F);
    CHECK_EQUAL(FakeChange::valueOf(strengthPlace), 0.5F);
    CHECK(test::select("Look"));
    CHECK(test::shows("Mine"));
    CHECK(!test::shows("changed"));
}

TEST(savesTheScreenEffectToo) {
    openLooks("screen_effect_strength=70");
    test::press(buttons::circle);
    CHECK(test::choose("Screen Effects"));
    CHECK(test::choose("All screen effects"));
    std::string group;
    for (const CatalogGroup &each : screenEffectGroups) {
        group = sameText(each.name, "Photo mode") ? "Photo mode (" + std::to_string(each.entries.size()) + ")" : group;
    }
    CHECK(test::choose(group.c_str()));
    CHECK(test::choose(filterName));
    test::frame();
    CHECK_EQUAL(ScreenEffect::args[0].u, filter);
    closeMenu();
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Film Looks"));
    saveAs("With a filter");
    const FilmLookFile file = read(FakeFiles::looks().at("With a filter.ini"));
    CHECK_EQUAL(file.look.filter, filter);
    CHECK_EQUAL(file.look.filterStrength, 70);

    /* A filter in a look takes the place of that from the list. */
    CHECK_EQUAL(chosenScreenEffect(), 0U);
    test::frame();
    CHECK_EQUAL(ScreenEffect::args[0].u, filter);
    CHECK_EQUAL(ScreenEffectStrength::args[0].f, 0.7F);
}

TEST(neverReplacesAFile) {
    openLooks();
    CHECK(test::choose("Heat"));
    FakeFiles::looks()["Mine.ini"] = "the first";
    saveAs("Mine");
    saveAs("Mine");
    CHECK_EQUAL(FakeFiles::looks().at("Mine.ini"), "the first");
    CHECK(read(FakeFiles::looks().at("Mine 2.ini")).look == readyLooks::heat.look);
    CHECK_EQUAL(read(FakeFiles::looks().at("Mine 3.ini")).name, "Mine");
}

TEST(stopsWhenAllNamesAreTaken) {
    openLooks();
    CHECK(test::choose("Heat"));
    FakeFiles::looks()["Mine.ini"] = "";
    for (int32_t i = 2; i <= 99; i++) {
        FakeFiles::looks()["Mine " + std::to_string(i) + ".ini"] = "";
    }
    saveAs("Mine");
    FakeFiles::frames(150);
    CHECK_EQUAL(FakeFiles::looks().size(), 99U);
    CHECK_EQUAL(test::game.help, "The look could not be saved.");
}

TEST(makesAFileNameOfAnyName) {
    openLooks();
    CHECK(test::choose("Heat"));
    saveAs("../a:b*c?");
    saveAs("   ");
    saveAs("\xC3\x89t\xC3\xA9 ~1~");
    CHECK(FakeFiles::looks().contains("-.-a-b-c-.ini"));
    CHECK(FakeFiles::looks().contains("My look.ini"));
    CHECK(FakeFiles::looks().contains("\xC3\x89t\xC3\xA9 -1-.ini"));
}

TEST(savesOnlyWhatThereIs) {
    openLooks();
    picture::strength = 50;
    CHECK(test::choose("Save as my own look"));
    CHECK_EQUAL(test::game.help, "Choose a look or move a slider first.");
    CHECK_EQUAL(fake::Keyboard::opened, 0);

    /* The loader is gone. */
    CHECK(test::choose("Heat"));
    CHECK(test::choose("Save as my own look"));
    fake::Keyboard::confirm("Mine");
    test::frames(400);
    CHECK_EQUAL(test::game.help, "The look could not be saved.");
    CHECK(picture::look == readyLooks::heat.look);
}

/* --- Other versions of the game ------------------------------------------------------------------ */

TEST(worksWithoutTheColours) {
    openLooks();
    test::remove(menu::values::pictureColors);
    CHECK(test::choose("Noir"));
    test::frame();
    CHECK_EQUAL(FakeChange::shown, 0U);
    CHECK_EQUAL(FakeEditor::shown(FakeEditor::contrast), 0.34F);
}

TEST(aLookNeedsTheEffects) {
    openLooks();
    test::remove(menu::natives::pictureEffectSide);
    CHECK(test::choose("Noir"));
    CHECK(test::choose("Surprise me"));
    CHECK(test::choose("No look"));
    test::frame();
    CHECK(picture::look == FilmLook{});
}
