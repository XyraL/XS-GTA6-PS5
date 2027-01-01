#include "misc/film_looks.hpp"

#include "common/file_name.hpp"
#include "common/fixed_list.hpp"
#include "misc/colours.hpp"
#include "misc/film_look_file.hpp"
#include "misc/misc.hpp"
#include "misc/ready_looks.hpp"
#include "ol_version.hpp"

using namespace ol;

namespace {

/* --- The look that is on ------------------------------------------------------------------------ */

constexpr IntRange strengthRange = {.min = 0, .max = 100, .step = 5, .initial = 100};

char name[lookNameSize]; /* of the last look that was chosen */
uint32_t print[1];       /* tells whether the player changed it since */

struct Kept {
    FilmLook look;
    char name[lookNameSize] = {};
    uint32_t print = 0;
    int32_t strength = strengthRange.initial;
};

Kept before; /* the last look was chosen */
bool hasBefore;

/* As all sliders are now, and the row of the Colours page. */
FilmLook lookNow() {
    FilmLook look = withColourRow(picture::look);
    if (look.filter == 0) {
        look.filterStrength = lookRanges::filter.initial;
    }
    return look;
}

/* A number that is another one for almost every look. */
uint32_t printOf(const FilmLook &look) {
    uint32_t hash = 0x811c9dc5;
    const auto add = [&hash](uint32_t number) { hash = (hash ^ number) * 0x01000193; };
    for (const LookNumber &each : lookNumbers) {
        add(static_cast<uint32_t>(look.*each.number));
    }
    add(look.noVignette ? 1 : 0);
    add(look.noDarkEdges ? 1 : 0);
    add(look.filter);
    add(static_cast<uint32_t>(look.filterStrength));
    return hash;
}

Kept keep(const FilmLook &look, const char *itsName, int32_t strength) {
    Kept kept = {.look = look, .print = printOf(look), .strength = strength};
    copyText(kept.name, itsName);
    return kept;
}

void put(const Kept &kept) {
    before = keep(lookNow(), name, picture::strength);
    before.print = print[0];
    hasBefore = true;
    turnOffColourRow();
    if (kept.look.filter != 0) {
        stopScreenEffect(); /* there is only one at a time */
    }
    picture::look = kept.look;
    picture::strength = kept.strength;
    copyText(name, kept.name);
    print[0] = kept.print;
}

/* The player would not see one with a strength of 0. */
void use(const FilmLook &look, const char *itsName) {
    put(keep(look, itsName, picture::strength > 0 ? picture::strength : strengthRange.initial));
}

void goBack() {
    if (!hasBefore) {
        showHelp("You have not chosen a look yet.");
        return;
    }
    const Kept last = before;
    put(last);
}

void writeLookNow(TextWriter &out) {
    const FilmLook now = lookNow();
    if (now == FilmLook{}) {
        out.append("Off");
    } else if (name[0] == '\0') {
        out.append("Your own");
    } else {
        out.append(name, printOf(now) == print[0] ? "" : ", changed");
    }
}

/* Somewhere between two of the ready looks. */
void surprise() {
    constexpr int32_t least = 30; /* percent of the second one */
    constexpr int32_t most = 70;
    constexpr int32_t looks = count(readyLooks::all);
    const int32_t first = randomBelow(looks);
    const int32_t second = (first + 1 + randomBelow(looks - 1)) % looks;
    const ReadyLook &one = *readyLooks::all[first];
    const ReadyLook &other = *readyLooks::all[second];
    const int32_t part = least + randomBelow(most - least + 1);
    FilmLook both;
    for (const LookNumber &each : lookNumbers) {
        const int32_t from = one.look.*each.number;
        both.*each.number = from + ((other.look.*each.number - from) * part / 100);
    }
    char names[lookNameSize];
    TextWriter(names).append(one.name, " + ", other.name);
    use(both, names);
}

/* --- Comparing ---------------------------------------------------------------------------------- */

constexpr uint32_t compareButton = buttons::touchpad;

extern Page lookFilesPage;

bool isOn(const Page &page) {
    const Item *const item = selectedItem();
    return item && item >= page.items.begin() && item < page.items.end();
}

void updateCompare() {
    static bool isTaken; /* until the player lets go, or the game would see it then */
    const Input &input = padInput();
    const bool isHere = isOn(filmLooksPage) || isOn(lookFilesPage) || isOn(picturePage) || isOn(coloursPage);
    const bool isHeld = input.isHeld(compareButton);
    isTaken = isHeld && (isTaken || (isHere && input.isPressed(compareButton)));
    picture::isComparing = isTaken && isHere;
    if (isTaken || isHere) {
        hideFromGame(compareButton);
    }
}

/* --- Saving ------------------------------------------------------------------------------------- */

constexpr char ending[] = ".ini";

FilmLookFile saving;
int32_t savingNumber;

/* What the player sees now. */
FilmLook lookToSave() {
    FilmLook look = mixed(lookNow(), picture::strength);
    look.noVignette = look.noVignette || noVignette;
    look.noDarkEdges = look.noDarkEdges || noDarkEdges;
    if (chosenScreenEffect() != 0) {
        look.filter = chosenScreenEffect();
        look.filterStrength = screenEffectStrength();
    }
    return look;
}

void writeLookFile(const char *file) {
    static char text[2048];
    TextWriter out(text);
    writeFilmLook(saving, out);
    writeFile(FileFolder::Looks, file, {text, static_cast<int32_t>(out.length())}, [](const FileAnswer &answer) {
        if (answer.result != FileResult::Done) {
            showHelp("The look could not be saved.");
            return;
        }
        put(keep(saving.look, saving.name, strengthRange.initial));
        showHelp("Saved in the looks folder.");
    });
}

/* Another file is never replaced: the next one gets a number. */
void saveUnderFreeName() {
    constexpr int32_t mostNumbers = 99;
    static char file[longestFileName + 1];
    writeFileName(file, saving.name, savingNumber, ending);
    const bool isAsking = readFile(FileFolder::Looks, file, 0, [](const FileAnswer &answer) {
        if (answer.result == FileResult::NotThere) {
            writeLookFile(file);
        } else if (answer.result == FileResult::Done && savingNumber < mostNumbers) {
            savingNumber++;
            saveUnderFreeName();
        } else {
            showHelp("The look could not be saved.");
        }
    });
    if (!isAsking) {
        showHelp("Wait for the last file.");
    }
}

void saveAs(const char *typed) {
    while (*typed == ' ') {
        typed++;
    }
    size_t length = textLength(typed);
    while (length > 0 && typed[length - 1] == ' ') {
        length--;
    }
    saving = {.look = lookToSave()};
    copyLookName(saving.name, typed, length);
    if (saving.name[0] == '\0') {
        copyText(saving.name, "My look");
    }
    savingNumber = 1;
    saveUnderFreeName();
}

void save() {
    if (lookToSave() == FilmLook{}) {
        showHelp("Choose a look or move a slider first.");
    } else if (!typeText("Name of your look", "", saveAs)) {
        showHelp("The keyboard cannot open right now.");
    }
}

/* --- Looks from files --------------------------------------------------------------------------- */

constexpr int32_t mostFiles = 128; /* as many as the loader lists */

struct Row {
    char file[longestFileName + 1] = {};
    char label[longestFileName + 1] = {}; /* without the ending */
};

FixedList<Row, mostFiles> rows;
FixedList<Item, mostFiles + 8> fileItems;
bool wantsList;
bool hasListed;
const Row *opening;

/* Most are smaller than 1 KB. */
constexpr uint32_t mostBytes = 0x4000;

void useFile(const FileAnswer &answer) {
    if (answer.result != FileResult::Done) {
        showHelp("The file could not be read.");
        return;
    }
    FilmLookFile file;
    if (answer.total <= mostBytes) {
        file = readFilmLook({reinterpret_cast<const char *>(answer.bytes.begin()), answer.bytes.size()});
    }
    if (file.used == 0) {
        showHelp("This file is not a film look.");
        return;
    }
    if (file.name[0] == '\0') {
        copyLookName(file.name, opening->label, textLength(opening->label));
    }
    use(file.look, file.name);

    char text[192];
    TextWriter out(text);
    out.append(file.name);
    if (file.author[0] != '\0') {
        out.append(" by ", file.author);
    }
    if (file.skipped > 0) {
        out.append("~n~Lines that make no sense here: ", file.skipped);
    }
    showHelp(text);
}

void open(const Item &item) {
    if (isFileBusy()) {
        showHelp("Wait for the last file.");
        return;
    }
    opening = &item.context<Row>();
    readFile(FileFolder::Looks, opening->file, 0, useFile);
}

void writeFilesPage() {
    fileItems.clear();
    fileItems.add(Info("Look", writeLookNow));
    for (const Row &row : rows) {
        fileItems.add(Action(row.label, open).with(&row).icon(icons::laptop).needs(needs<pictureNeeds>));
    }
    if (rows.isEmpty()) {
        fileItems.add(Info(hasListed ? "No looks yet" : "Looking", nullptr)
                          .about("Save one of your own, or put .ini files into the folder below"));
    }
    fileItems.add(Section("More"));
    if (rows.isFull()) {
        fileItems.add(Info("Only the first", nullptr).showing("128 files are here"));
    }
    fileItems.add(
        Info("Folder", nullptr).showing(files::looks).about("Send files there with FTP; share yours from there too"));
    fileItems.add(Action("Look for new files", [] { wantsList = true; }));
    lookFilesPage.items = fileItems;
}

void showFiles(List<const ListedFile> files) {
    rows.clear();
    for (const ListedFile &file : files) {
        Row row;
        copyText(row.file, file.name);
        copyText(row.label, sizeof row.label, file.name, textLength(file.name) - textLength(ending));
        rows.add(row);
    }
    hasListed = true;
    writeFilesPage();
}

Page lookFilesPage = {
    .title = "My Film Looks",
    .opened =
        [](const Page & /*page*/) {
            writeFilesPage();
            wantsList = true;
        },
};

/* --- The page ----------------------------------------------------------------------------------- */

constexpr Item row(const ReadyLook &look) {
    return Action(look.name,
                  [](const Item &item) {
                      const auto &chosen = item.context<ReadyLook>();
                      use(chosen.look, chosen.name);
                  })
        .with(&look)
        .icon(icons::square, look.color)
        .needs(needs<pictureNeeds>)
        .about(look.about);
}

constexpr Item items[] = {
    Info("Look", writeLookNow),
    Number("Strength", picture::strength, strengthRange, "%")
        .needs(needs<pictureNeeds>)
        .about("How much of the look you see"),
    Info("Compare", nullptr)
        .showing("hold the touchpad")
        .about("Shows the picture without the look, also on the pages with the sliders"),
    Submenu("Change it", picturePage).icon(icons::brush).about("All sliders and colours; then save it as your own"),
    Submenu("My film looks", lookFilesPage).icon(icons::laptop).about("Those you saved, and those from others"),
    Action("Save as my own look", save)
        .needs(needs<pictureNeeds, typingNeeds>)
        .about("Makes a file with what you see now, which you can share"),
    Action("Surprise me", surprise).needs(needs<pictureNeeds>).about("Mixes two of the looks below"),
    Action("Undo", goBack).needs(needs<pictureNeeds>).about("The picture as it was before the last look you chose"),
    Action("No look", [] { put({}); }).needs(needs<pictureNeeds>).about("All sliders and colours as in the game"),
    Section("Natural"),
    row(readyLooks::clean),
    row(readyLooks::postcard),
    row(readyLooks::goldenHour),
    row(readyLooks::coldMorning),
    row(readyLooks::storm),
    row(readyLooks::deepBlack),
    Section("Cinema"),
    row(readyLooks::nightDrive),
    row(readyLooks::heat),
    row(readyLooks::steel),
    row(readyLooks::nightShift),
    row(readyLooks::moonlight),
    row(readyLooks::noir),
    Section("Old"),
    row(readyLooks::oldPhoto),
    row(readyLooks::oldTape),
    row(readyLooks::washedFilm),
    row(readyLooks::seventies),
    Section("Bold"),
    row(readyLooks::pastel),
    row(readyLooks::neonRush),
    row(readyLooks::deepSea),
    row(readyLooks::redLight),
};

constexpr Setting settings[] = {
    {"film_look", name},
    {"film_look_print", print},
    {"film_look_strength", picture::strength, strengthRange},
    {"film_look_no_vignette", picture::look.noVignette, false},
    {"film_look_no_dark_edges", picture::look.noDarkEdges, false},
    {"film_look_filter", List<uint32_t>(&picture::look.filter, 1)},
    {"film_look_filter_strength", picture::look.filterStrength, lookRanges::filter},
};

void init() {
    picture::isComparing = false;
    hasBefore = false;
    hasListed = false;
    wantsList = false;
    rows.clear();
    writeFilesPage();
}

void frame() {
    updateCompare();
    if (wantsList && listFiles(FileFolder::Looks, showFiles)) {
        wantsList = false;
    }
}

} // namespace

const Feature filmLooksFeature = {.settings = settings, .init = init, .frame = frame};

const Page filmLooksPage = {.title = "Film Looks", .items = items};
