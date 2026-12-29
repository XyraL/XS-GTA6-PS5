#include "check.hpp"
#include "wave_file.hpp"

#include "ol_loader/script_folder.hpp"

#include <memory>

using namespace ol;
using namespace ol::loader;

namespace {

/* What the core does. */
struct Reader {
    std::unique_ptr<ScriptBox> box = std::make_unique<ScriptBox>();

    [[nodiscard]] uint64_t address() const { return reinterpret_cast<uint64_t>(box.get()); }

    [[nodiscard]] std::string text(int index) const {
        const ScriptBox::File &file = box->files[index];
        return {box->text + file.start, file.size};
    }
};

void waitForLooks(ScriptFolder &folder, uint32_t looks) {
    for (uint32_t i = 0; i < looks * ScriptFolder::pollsBetweenLooks; i++) {
        folder.poll();
    }
}

} // namespace

TEST(readsTheScripts) {
    const SongFolder folder;
    folder.write("zoo.lua", "print('zoo')");
    folder.write("Bank Job.LUA", "print('bank')");
    folder.write("notes.txt", "no");
    folder.write(".hidden.lua", "no");
    folder.write(".lua", "no");
    folder.write("empty.lua", "");
    const Reader reader;
    ScriptFolder scripts(Process(1), reader.address(), folder.path());
    scripts.poll();
    CHECK_EQUAL(reader.box->count, 0U); /* nobody asked yet */

    reader.box->wanted = 1;
    scripts.poll();
    CHECK_EQUAL(reader.box->list, 1U);
    CHECK_EQUAL(reader.box->count, 3U);
    CHECK_EQUAL(reader.box->files[0].name, "Bank Job");
    CHECK_EQUAL(reader.box->files[1].name, "empty");
    CHECK_EQUAL(reader.box->files[2].name, "zoo");
    CHECK_EQUAL(reader.text(0), "print('bank')");
    CHECK_EQUAL(reader.text(1), "");
    CHECK_EQUAL(reader.text(2), "print('zoo')");
}

TEST(saysWhichScriptsDoNotFit) {
    const SongFolder folder;
    folder.write("a.lua", std::string(ScriptBox::mostText + 1, 'x'));
    for (const char name : {'b', 'c', 'd', 'e', 'f'}) {
        folder.write(std::string(1, name) + ".lua", std::string(ScriptBox::mostText, name));
    }
    folder.write("g" + std::string(60, 'x') + ".lua", "");
    const Reader reader;
    ScriptFolder scripts(Process(1), reader.address(), folder.path());
    reader.box->wanted = 1;
    scripts.poll();
    CHECK_EQUAL(reader.box->count, 7U);
    CHECK(reader.box->files[0].problem == ScriptBox::Problem::TooLarge);
    CHECK(reader.box->files[1].problem == ScriptBox::Problem::None);
    CHECK_EQUAL(reader.text(4), std::string(ScriptBox::mostText, 'e'));
    CHECK(reader.box->files[5].problem == ScriptBox::Problem::NoRoom);
    CHECK_EQUAL(reader.box->files[6].name, "g" + std::string(ScriptBox::nameSize - 2, 'x'));
}

TEST(usesOnlySoManyScripts) {
    const SongFolder folder;
    for (int i = 0; i < ScriptBox::mostScripts + 5; i++) {
        folder.write(std::to_string(100 + i) + ".lua", "x");
    }
    const Reader reader;
    ScriptFolder scripts(Process(1), reader.address(), folder.path());
    reader.box->wanted = 1;
    scripts.poll();
    CHECK_EQUAL(reader.box->count, uint32_t{ScriptBox::mostScripts});
}

TEST(tellsWhenTheFolderChanges) {
    const SongFolder folder;
    folder.write("a.lua", "1");
    const Reader reader;
    ScriptFolder scripts(Process(1), reader.address(), folder.path());
    reader.box->wanted = 1;
    scripts.poll();
    waitForLooks(scripts, 3);
    CHECK_EQUAL(reader.box->changes, 0U);

    folder.write("b.lua", "2");
    waitForLooks(scripts, 1);
    CHECK_EQUAL(reader.box->changes, 0U); /* it may still be on its way */
    waitForLooks(scripts, 3);
    CHECK_EQUAL(reader.box->changes, 1U); /* only once */
    CHECK_EQUAL(reader.box->count, 1U);   /* nothing is written before the core asks */

    reader.box->wanted = 2;
    scripts.poll();
    CHECK_EQUAL(reader.box->count, 2U);
    waitForLooks(scripts, 3);
    CHECK_EQUAL(reader.box->changes, 1U);

    folder.write("b.lua", "different");
    waitForLooks(scripts, 3);
    CHECK_EQUAL(reader.box->changes, 2U);
    std::filesystem::remove(folder.path("b.lua"));
    reader.box->wanted = 3;
    scripts.poll();
    CHECK_EQUAL(reader.box->count, 1U);
}
