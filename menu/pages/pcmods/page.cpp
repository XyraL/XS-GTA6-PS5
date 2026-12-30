#include "pcmods/mod.hpp"
#include "pcmods/pcmods.hpp"

using namespace ol;

namespace pcMods {

namespace {

FixedList<Item, (most * 3) + mostPages + 16> rows;

void switchFile(const Item &item) {
    auto &file = const_cast<File &>(item.context<File>());
    setOn(file, file.isOn);
}

void lookAgain() {
    lookForFiles();
    showHelp("Looking for mods.");
}

void stopThem() {
    stopAll();
    showHelp("All PC mods are off.");
}

void addFiles() {
    for (File &file : files) {
        rows.add(Toggle(file.label, file.isOn)
                     .icon(icons::laptop)
                     .onChange(switchFile)
                     .with(&file)
                     .about("Only use mods that you trust: a bad one can crash the game"));
        if (file.problem[0] != '\0') {
            rows.add(Info("Problem", nullptr).showing("see below").about(file.problem));
        }
        for (int32_t i = 0; i < mostPages; i++) {
            if (const Page *const page = pageOf(file.mod, i)) {
                rows.add(Submenu(page->title, *page));
            }
        }
    }
}

void addNote(PcModSupport support) {
    if (support == PcModSupport::HiddenCode) {
        rows.add(Info("Not possible in this copy", nullptr)
                     .about("Full use may only work with the PKG version of the game, not a disc or store copy"));
    } else if (support == PcModSupport::NoRoom) {
        rows.add(Info("Not ready yet", nullptr)
                     .about("Put .asi or .dll files into the folder below, then start the game and Vexx again"));
    } else if (files.isEmpty()) {
        rows.add(Info("No mods yet", nullptr).about("Put .asi or .dll files for ViceHook into the folder below"));
    }
}

void writeList() {
    const PcModSupport support = pcModSupport();
    rows.clear();
    rows.add(Section("My mods"));
    if (support == PcModSupport::Ready) {
        addFiles();
    }
    addNote(support);
    if (support == PcModSupport::Ready) {
        rows.add(Section("Keys for mods"));
        rows.add(Submenu("Press a key", keysPage).about("Most mods open with a key, such as F7: press it here"));
        rows.add(Choice("Controller as keyboard", padMode, padModeNames)
                     .about("The D-pad, Cross (enter) and Circle (back) go to mods, and not to the game"));
        rows.add(Action("Stop all mods", stopThem).about("What they made goes away"));
    }
    rows.add(Section("More"));
    rows.add(Info("Last message", [](TextWriter &out) { out.append(message[0] != '\0' ? message : "None yet"); }));
    rows.add(Info("Folder", nullptr).showing(ol::files::mods).about("Send mods there with FTP, each with its .ini"));
    rows.add(Action("Look for new files", lookAgain));
    rows.add(Info("Works best with", nullptr)
                 .showing("the PKG version")
                 .about("Full use may only work with the PKG version of the game. Not every PC mod can work"));
    pcModsPage.items = rows;
}

} // namespace

void changeList() {
    if (pcModsPage.items.size() != 0) {
        writeList();
    }
}

} // namespace pcMods

Page pcModsPage = {
    .title = "PC Mods",
    .opened =
        [](const Page & /*page*/) {
            pcMods::writeList();
            pcMods::lookForFiles();
        },
};
