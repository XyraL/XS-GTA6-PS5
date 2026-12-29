#include "scripts/script.hpp"
#include "scripts/scripts.hpp"

/* The list of scripts, and a page for each of them. */

using namespace ol;

namespace scripts {

namespace {

constexpr int32_t mostOwnRows = 6; /* on the page of a script, above those that it made */

Page pages[most];
FixedList<Item, most + 8> listRows;

/* Of the page that is open. All of them would need too much memory. */
Item scriptRows[mostOwnRows + mostRowsOfScript];
int32_t openPlace = -1;
bool haveChanged;

/* --- The page of a script --------------------------------------------------------------------------- */

void switchScript(const Item &item) {
    auto &script = const_cast<Script &>(item.context<Script>());
    setOn(script, script.isOn);
}

void restartScript(const Item &item) {
    startAgain(const_cast<Script &>(item.context<Script>()));
}

int32_t writeScriptRows(Script &script) {
    int32_t size = 0;
    scriptRows[size++] = Toggle("Run this script", script.isOn)
                             .onChange(switchScript)
                             .with(&script)
                             .about("It starts again with the game for as long as this is on");
    if (script.problem[0] != '\0') {
        scriptRows[size++] = Info("Problem", nullptr).showing("see below").about(script.problem);
    }
    if (script.isOn) {
        scriptRows[size++] = Action("Start it again", restartScript)
                                 .with(&script)
                                 .about("From the beginning; a changed file does this by itself");
        size += writeRows(script, {scriptRows + size, count(scriptRows) - size});
    }
    return size;
}

void openScript(const Page &page) {
    openPlace = static_cast<int32_t>(&page - pages);
    for (Page &other : pages) {
        other.items = {};
    }
    Script &script = all[openPlace];
    pages[openPlace].items = {scriptRows, script.isThere ? writeScriptRows(script) : 0};
}

const char *stateOf(const Script &script) {
    if (script.hasFailed || (script.isOn && script.problem[0] != '\0')) {
        return " (problem)";
    }
    return script.isOn ? " (on)" : "";
}

/* --- The list --------------------------------------------------------------------------------------- */

void lookAgain() {
    ScriptFiles::read();
    showHelp("Looking for scripts.");
}

void stopThem() {
    stopAll();
    showHelp("All scripts are off.");
}

/* By name, like the files. */
void addScripts() {
    static char labels[most][64];
    for (int32_t file = 0; file < most; file++) {
        for (const Script &script : all) {
            const int32_t place = placeOf(script);
            if (!script.isThere || script.file != file) {
                continue;
            }
            pages[place].title = script.title;
            pages[place].opened = openScript;
            TextWriter(labels[place]).append(script.title, stateOf(script));
            listRows.add(Submenu(labels[place], pages[place]).icon(isRunning(script) ? icons::bolt : icons::laptop));
        }
    }
}

void writeList() {
    listRows.clear();
    listRows.add(Section("Scripts"));
    addScripts();
    if (listRows.size() == 1) {
        listRows.add(Info("No scripts yet", nullptr)
                         .about("Put .lua files into the folder below, and they show up here by themselves"));
    }
    listRows.add(Section("More"));
    listRows.add(Info("Folder", nullptr)
                     .showing(files::scripts)
                     .about("Scripts are small programs in Lua that others made"));
    listRows.add(Action("Look for new scripts", lookAgain)
                     .about("Reads the folder again, which also happens by itself"));
    listRows.add(Action("Stop all scripts", stopThem).about("What they made goes away, and they stay off"));
    scriptsPage.items = listRows;
}

} // namespace

void changePages() {
    haveChanged = true;
}

void updatePages() {
    if (!haveChanged) {
        return;
    }
    haveChanged = false;
    writeList();
    if (openPlace >= 0) {
        openScript(pages[openPlace]);
    }
}

} // namespace scripts

Page scriptsPage = {
    .title = "Vexx Scripts",
    .opened = [](const Page & /*page*/) { scripts::writeList(); },
};
