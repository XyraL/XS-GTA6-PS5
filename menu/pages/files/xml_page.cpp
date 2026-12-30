#include "common/fixed_list.hpp"
#include "files/files.hpp"
#include "ol_version.hpp"

using namespace ol;

namespace {

constexpr int32_t mostFiles = 64;

struct Row {
    char file[longestFileName + 1] = {};
    char label[longestFileName + 1] = {}; /* without the ending */
};

FixedList<Row, mostFiles> rows;
FixedList<Item, mostFiles + 20> items;
bool hasListed;
char result[128];

constexpr const char *placeNames[] = {"Where they belong", "In front of me", nullptr};
int32_t place;

void tell(const char *text) {
    copyText(result, text);
    showHelp(text);
}

/* --- The list ----------------------------------------------------------------------------------- */

void writePage();

void look() {
    listFiles(FileFolder::Xml, [](List<const ListedFile> files) {
        constexpr size_t endingLength = 4;
        rows.clear();
        for (const ListedFile &file : files) {
            Row row;
            copyText(row.file, file.name);
            copyText(row.label, sizeof row.label, file.name, textLength(file.name) - endingLength);
            rows.add(row);
        }
        hasListed = true;
        writePage();
    });
}

/* --- Loading ------------------------------------------------------------------------------------- */

/* The first element says what it is. */
void use(List<const char> text) {
    XmlReader xml(text);
    if (!xml.next()) {
        tell("This is not an XML file.");
        return;
    }
    if (xml.isStart("Vehicle")) {
        tell(xmlFiles::loadCar(text) ? "Your car is on its way." : "The car could not be loaded.");
    } else if (xml.isStart("Outfit")) {
        tell(xmlFiles::loadOutfit(text) ? "You wear it now." : "The outfit could not be loaded.");
    } else if (xml.isStart("SpoonerPlacements")) {
        if (xmlFiles::maps::load(text, place == 1)) {
            copyText(result, "");
            showHelp("Building the map.");
        } else {
            tell("There is nothing in this map that GTA 6 has.");
        }
    } else if (xml.isStart("OutfitPedData")) {
        tell("This outfit is for GTA 5. Its clothes are not in GTA 6.");
    } else {
        tell("This kind of XML file is not known here.");
    }
}

void open(const Item &item) {
    const bool isOpening = readFile(FileFolder::Xml, item.context<Row>().file, 0, [](const FileAnswer &answer) {
        if (answer.result != FileResult::Done) {
            tell("The file could not be read.");
        } else if (answer.total > mostFileBytes) {
            tell("The file is larger than 1 MB.");
        } else {
            use({reinterpret_cast<const char *>(answer.bytes.begin()), answer.bytes.size()});
        }
    });
    if (!isOpening) {
        showHelp("Wait for the last file.");
    }
}

/* --- Saving -------------------------------------------------------------------------------------- */

char written[0x40000];
size_t writtenLength;

bool isTaken(const char *file) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Row &row : rows) {
        if (sameText(row.file, file)) {
            return true;
        }
    }
    return false;
}

/* Another file is never replaced: the next one gets a number. */
void writeName(char (&out)[longestFileName + 1], const char *typed) {
    constexpr size_t longest = 48;
    constexpr int32_t mostNumbers = 99;
    char name[longest] = {};
    copyText(name, *typed != '\0' ? typed : "vexx");
    for (char &letter : name) {
        const bool isOdd = letter == '/' || letter == '\\' || letter == ':' || letter == '*' || letter == '?' ||
                           letter == '"' || letter == '<' || letter == '>' || letter == '|';
        letter = isOdd ? '-' : letter;
    }
    name[0] = name[0] == '.' ? '-' : name[0];
    TextWriter(out).append(name, ".xml");
    for (int32_t i = 2; isTaken(out) && i <= mostNumbers; i++) {
        TextWriter(out).append(name, " ", i, ".xml");
    }
}

void saveAs(const char *typed) {
    char file[longestFileName + 1] = {};
    writeName(file, typed);
    const bool isSaving =
        writeFile(FileFolder::Xml, file, {written, static_cast<int32_t>(writtenLength)}, [](const FileAnswer &answer) {
            tell(answer.result == FileResult::Done ? "Saved in the xml folder." : "The file could not be written.");
        });
    if (!isSaving) {
        showHelp("Wait for the last file.");
    }
    hasListed = false;
}

void askName(const TextWriter &out) {
    writtenLength = out.length();
    if (out.isFull()) {
        tell("That is too much for one file.");
    } else if (!typeText("Name of the file", "", saveAs)) {
        showHelp("The keyboard cannot open right now.");
    }
}

void saveMap() {
    TextWriter out(written);
    if (xmlFiles::maps::save(out) == 0) {
        showHelp("Spawn something first: objects, cars or people.");
        return;
    }
    askName(out);
}

void saveCar() {
    TextWriter out(written);
    if (xmlFiles::saveCar(out)) {
        askName(out);
    }
}

void saveOutfit() {
    TextWriter out(written);
    if (xmlFiles::saveOutfit(out)) {
        askName(out);
    }
}

/* --- The page ------------------------------------------------------------------------------------ */

void writeResult(TextWriter &out) {
    const size_t before = out.length();
    out.append(result);
    if (out.length() == before) {
        xmlFiles::maps::writeState(out);
    }
    if (out.length() == before) {
        out.append("None yet");
    }
}

void writePage() {
    static constexpr const OffsetId *mapNeeds = needs<xmlFiles::maps::needs>;
    items.clear();
    items.add(Section("My files"));
    for (const Row &row : rows) {
        items.add(Action(row.label, open).with(&row).icon(icons::laptop));
    }
    if (rows.isEmpty()) {
        items.add(Info(hasListed ? "No files yet" : "Looking", nullptr)
                      .about("Put .xml files into the folder below: maps, cars or outfits"));
    }
    items.add(Info("Last file", writeResult));
    items.add(Section("Maps"));
    items.add(Choice("Put maps", place, placeNames)
                  .about("Where they belong takes you there; use In front of me for maps from GTA 5"));
    items.add(Action("Remove the maps", [] {
                  copyText(result, "");
                  showHelp(xmlFiles::maps::removeAll() ? "The maps are gone." : "There is no map to remove.");
              }).needs(mapNeeds));
    items.add(Section("Save as a file"));
    items.add(Action("Save what I spawned as a map", saveMap)
                  .needs(needs<xmlFiles::maps::needs, typingNeeds, menu::natives::entityAttached>)
                  .about("Objects, cars and people from this menu, with their places and sizes"));
    items.add(Action("Save this car", saveCar)
                  .needs(needs<typingNeeds, Vehicle::partNeeds>)
                  .about("The one you sit in or used last, with its paint and parts"));
    items.add(Action("Save my outfit", saveOutfit).needs(needs<typingNeeds>).about("What you wear now"));
    items.add(Section("More"));
    items.add(
        Info("Folder", nullptr).showing(files::xml).about("Send files there with FTP; share yours from there too"));
    items.add(Action("Look for new files", look));
    xmlPage.items = items;
}

constexpr Setting settings[] = {
    {"xml_place", place, placeNames, 0},
};

} // namespace

const Feature xmlFeature = {
    .settings = settings,
    .init =
        [] {
            xmlFiles::maps::forget();
            rows.clear();
            hasListed = false;
            copyText(result, "");
            writePage();
        },
    .frame = xmlFiles::maps::frame,
};

Page xmlPage = {
    .title = "XML Files",
    .opened =
        [](const Page & /*page*/) {
            writePage();
            look();
        },
};
