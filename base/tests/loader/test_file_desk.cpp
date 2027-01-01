#include "check.hpp"
#include "wave_file.hpp"

#include "ol_loader/file_desk.hpp"

#include <cstring>
#include <memory>

using namespace ol;
using namespace ol::loader;

namespace {

/* What the core does. */
struct Asker {
    SongFolder xml;
    SongFolder mods;
    SongFolder looks;
    std::unique_ptr<FileBox> box = std::make_unique<FileBox>();
    FileDesk desk{Process(1), reinterpret_cast<uint64_t>(box.get()), {xml.path(), mods.path(), looks.path()}};

    FileBox::Answer ask(FileBox::Act act, FileBox::Folder folder, const std::string &name = "", uint32_t start = 0,
                        const std::string &text = "") {
        box->act = act;
        box->folder = folder;
        std::memset(box->name, 0, sizeof box->name);
        std::memcpy(box->name, name.data(), std::min(name.size(), sizeof box->name));
        box->start = start;
        box->size = static_cast<uint32_t>(text.size());
        std::memcpy(box->room, text.data(), text.size());
        box->asked++;
        desk.poll();
        CHECK_EQUAL(box->done, box->asked);
        return box->answer;
    }

    [[nodiscard]] std::string text() const { return {reinterpret_cast<const char *>(box->room), box->size}; }

    [[nodiscard]] std::string listed(uint32_t index) const {
        return reinterpret_cast<const FileBox::Listed *>(box->room)[index].name;
    }
};

constexpr auto xml = FileBox::Folder::Xml;
constexpr auto mods = FileBox::Folder::Mods;
constexpr auto looks = FileBox::Folder::Looks;

} // namespace

TEST(listsTheFilesOfAFolder) {
    Asker asker;
    asker.xml.write("ramps.xml", "<Map/>");
    asker.xml.write("Bridge.XML", "");
    asker.xml.write("notes.txt", "");
    asker.xml.write(".hidden.xml", "");
    asker.mods.write("trainer.asi", "MZ");
    asker.mods.write("trainer.ini", "");
    asker.mods.write("virus.exe", "");
    asker.looks.write("Noir.ini", "");
    asker.looks.write("noir.txt", "");
    CHECK(asker.ask(FileBox::Act::List, xml) == FileBox::Answer::Done);
    CHECK_EQUAL(asker.box->total, 2U);
    CHECK_EQUAL(asker.listed(0), "Bridge.XML");
    CHECK_EQUAL(asker.listed(1), "ramps.xml");
    CHECK(asker.ask(FileBox::Act::List, mods) == FileBox::Answer::Done);
    CHECK_EQUAL(asker.box->total, 2U);
    CHECK(asker.ask(FileBox::Act::List, looks) == FileBox::Answer::Done);
    CHECK_EQUAL(asker.box->total, 1U);
    CHECK_EQUAL(asker.listed(0), "Noir.ini");
    CHECK(hasMods(asker.mods.path()));
    CHECK(!hasMods(asker.xml.path()));
}

TEST(readsAFileInPieces) {
    Asker asker;
    const std::string large = std::string(FileBox::roomSize, 'a') + "the end";
    asker.xml.write("large.xml", large);
    CHECK(asker.ask(FileBox::Act::Read, xml, "large.xml") == FileBox::Answer::Done);
    CHECK_EQUAL(asker.box->size, uint32_t{FileBox::roomSize});
    CHECK_EQUAL(asker.box->total, static_cast<uint32_t>(large.size()));
    CHECK(asker.ask(FileBox::Act::Read, xml, "large.xml", FileBox::roomSize) == FileBox::Answer::Done);
    CHECK_EQUAL(asker.text(), "the end");
    CHECK(asker.ask(FileBox::Act::Read, xml, "large.xml", FileBox::roomSize * 3) == FileBox::Answer::Done);
    CHECK_EQUAL(asker.text(), "");
    CHECK(asker.ask(FileBox::Act::Read, xml, "gone.xml") == FileBox::Answer::NotThere);
}

TEST(writesAFile) {
    Asker asker;
    CHECK(asker.ask(FileBox::Act::Write, xml, "my map.xml", 0, "<Map/>") == FileBox::Answer::Done);
    CHECK(asker.ask(FileBox::Act::Read, xml, "my map.xml") == FileBox::Answer::Done);
    CHECK_EQUAL(asker.text(), "<Map/>");
}

/* Whatever a mod or a file name says, nothing else on the console is touched. */
TEST(staysInItsFolders) {
    Asker asker;
    for (const char *const name : {"../secret.xml", "a/b.xml", "..\\x.xml", ".x.xml", "", "x.sprx", "x.asi"}) {
        CHECK(asker.ask(FileBox::Act::Write, xml, name, 0, "no") == FileBox::Answer::NotAllowed);
        CHECK(asker.ask(FileBox::Act::Read, xml, name) == FileBox::Answer::NotAllowed);
    }
    CHECK(asker.ask(FileBox::Act::Write, mods, "x.asi", 0, "MZ") == FileBox::Answer::NotAllowed);
    CHECK(asker.ask(FileBox::Act::Write, mods, "x.ini", 0, "a=1") == FileBox::Answer::Done);
    CHECK(asker.ask(FileBox::Act::Write, mods, "x.log", 0, "one") == FileBox::Answer::Done);
    CHECK(asker.ask(FileBox::Act::Write, mods, "x.asi", 0, "MZ") == FileBox::Answer::NotAllowed);
    CHECK(asker.ask(FileBox::Act::None, mods, "x.ini") == FileBox::Answer::NotAllowed);
    CHECK(asker.ask(FileBox::Act::Write, looks, "x.ini", 0, "a=1") == FileBox::Answer::Done);
    for (const char *const name : {"../x.ini", "x.xml", "x.txt", "x.asi", ".ini"}) {
        CHECK(asker.ask(FileBox::Act::Write, looks, name, 0, "no") == FileBox::Answer::NotAllowed);
    }
}

TEST(knowsNoOtherFolders) {
    Asker asker;
    for (const uint32_t number : {FileBox::folderCount, UINT32_MAX}) {
        const auto folder = static_cast<FileBox::Folder>(number);
        CHECK(asker.ask(FileBox::Act::List, folder) == FileBox::Answer::NotAllowed);
        CHECK(asker.ask(FileBox::Act::Read, folder, "x.ini") == FileBox::Answer::NotAllowed);
        CHECK(asker.ask(FileBox::Act::Write, folder, "x.ini", 0, "a=1") == FileBox::Answer::NotAllowed);
    }
}
