#include "check.hpp"

#include "../../installer/pack.hpp"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

using namespace ol::installer;

namespace {

/* An empty folder that goes away again. */
class Folder {
  public:
    Folder() {
        char name[] = "/tmp/ol_installer_XXXXXX";
        path = mkdtemp(name);
    }
    ~Folder() { std::filesystem::remove_all(path); }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    [[nodiscard]] std::string read(const std::string &name) const {
        std::ifstream file(path + "/" + name);
        std::stringstream text;
        text << file.rdbuf();
        return text.str();
    }

    std::string path;
};

void add(Pack &pack, const std::string &name, const std::string &text) {
    const auto put = [&pack](const void *data, size_t size) {
        std::memcpy(pack.text + pack.size, data, size);
        pack.size += static_cast<uint32_t>(size);
    };
    const auto size = static_cast<uint32_t>(text.size());
    put(name.c_str(), name.size() + 1);
    put(&size, sizeof size);
    put(text.data(), text.size());
    pack.count++;
}

} // namespace

TEST(scriptsAreWrittenIntoTheFolder) {
    const Folder folder;
    const auto pack = std::make_unique<Pack>();
    add(*pack, "heist.lua", "notify('hands up')");
    add(*pack, "taxi work.lua", "");
    Result result = install(*pack, folder.path);
    CHECK_EQUAL(result.installed, 2);
    CHECK_EQUAL(result.failed, 0);
    CHECK_EQUAL(result.names, "heist, taxi work");
    CHECK_EQUAL(folder.read("heist.lua"), "notify('hands up')");
    CHECK(std::filesystem::exists(folder.path + "/taxi work.lua"));

    result = install(*pack, folder.path);
    CHECK_EQUAL(result.installed, 0);
    CHECK_EQUAL(result.same, 2);

    const auto next = std::make_unique<Pack>();
    add(*next, "heist.lua", "new");
    CHECK_EQUAL(install(*next, folder.path).installed, 1);
    CHECK_EQUAL(folder.read("heist.lua"), "new");
}

TEST(aBrokenPackDoesNoHarm) {
    const Folder folder;
    for (const char *const name : {"../out.lua", "/etc/out.lua", "out.elf", ".lua", ""}) {
        const auto pack = std::make_unique<Pack>();
        add(*pack, name, "x");
        CHECK_EQUAL(install(*pack, folder.path).failed, 1);
    }
    const auto pack = std::make_unique<Pack>();
    add(*pack, "a.lua", "text");
    pack->size--;
    CHECK_EQUAL(install(*pack, folder.path).failed, 1);
    pack->size = 3;
    CHECK_EQUAL(install(*pack, folder.path).failed, 1);
    pack->size = UINT32_MAX;
    pack->count = 5;
    CHECK_EQUAL(install(*pack, folder.path).installed, 1);
    CHECK_EQUAL(install(*pack, folder.path + "/not there").failed > 0, true);
    CHECK(!std::filesystem::exists(folder.path + "/../out.lua"));
}
