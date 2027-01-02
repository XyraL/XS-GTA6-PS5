#include "check.hpp"

#include "ol_loader/files.hpp"
#include "ol_loader/online.hpp"
#include "ol_loader/update.hpp"
#include "ol_loader/web.hpp"

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace ol;
using namespace ol::loader;

namespace {

namespace fs = std::filesystem;

std::string fromHex(const std::string &hex) {
    std::string out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16)));
    }
    return out;
}

template <size_t size> std::array<uint8_t, size> arrayOf(const std::string &hex) {
    std::array<uint8_t, size> out = {};
    const std::string bytes = fromHex(hex);
    std::memcpy(out.data(), bytes.data(), std::min(size, bytes.size()));
    return out;
}

/* A program on this computer that answers one connection after the other. */
class Listener {
  public:
    using Answer = std::string (*)(const std::string &question);

    explicit Listener(Answer answer, bool untilEnd = false) : answer_(answer), isUntilEnd_(untilEnd) {
        socket_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof address;
        CHECK(bind(socket_, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0);
        CHECK(listen(socket_, 4) == 0);
        getsockname(socket_, reinterpret_cast<sockaddr *>(&address), &size);
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this] { run(); });
    }
    Listener(const Listener &) = delete;
    Listener &operator=(const Listener &) = delete;
    ~Listener() {
        shutdown(socket_, SHUT_RDWR);
        close(socket_);
        thread_.join();
    }

    [[nodiscard]] uint16_t port() const { return port_; }

    std::vector<std::string> questions() {
        const std::lock_guard guard(mutex_);
        return questions_;
    }

  private:
    void run() {
        while (true) {
            const int other = accept(socket_, nullptr, nullptr);
            if (other < 0) {
                return;
            }
            std::string question;
            char part[4096];
            while (true) {
                const ssize_t size = recv(other, part, sizeof part, 0);
                if (size <= 0) {
                    break;
                }
                question.append(part, static_cast<size_t>(size));
                if (!isUntilEnd_ && question.find("\r\n\r\n") != std::string::npos) {
                    break;
                }
            }
            {
                const std::lock_guard guard(mutex_);
                questions_.push_back(question);
            }
            const std::string answer = answer_(question);
            send(other, answer.data(), answer.size(), MSG_NOSIGNAL);
            close(other);
        }
    }

    Answer answer_;
    bool isUntilEnd_;
    int socket_ = -1;
    uint16_t port_ = 0;
    std::thread thread_;
    std::mutex mutex_;
    std::vector<std::string> questions_;
};

/* --- The pretended website --- */

std::map<std::string, std::string> pages;

std::string site(const std::string &question) {
    const size_t start = question.find(' ') + 1;
    const std::string path = question.substr(start, question.find(' ', start) - start);
    const auto page = pages.find(path);
    if (page == pages.end()) {
        return "HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\n\r\nnone";
    }
    return "HTTP/1.1 200 OK\r\nServer: test\r\ncontent-length: " + std::to_string(page->second.size()) + "\r\n\r\n" +
           page->second;
}

std::string silent(const std::string & /*question*/) {
    return "";
}

/* Signed with a key that only was there to make them. */
constexpr char testKey[] = "31afea2d6cf5ff09803fae8c8af4e1886f94ad11b48574d546e2033c569c6218";
constexpr char fileHash[] = "8b3dc1dbb56314b6b4281afe68f1329d0e3f1c87fa84262432255c85895be2e6";

std::string noteOf(const std::string &name, const std::string &version, const std::string &signature) {
    return "xyral-update 1\nname " + name + "\nversion " + version + "\nsize 9000\nsha256 " + fileHash +
           "\nsignature " + signature + "\n";
}

const std::string note170 = noteOf("vexx", "1.7.0",
                                   "6947b25306ccd72644d00f41f5f45bc872099cbb4966fc5bbcda64353f014be6"
                                   "635f316d110ef4beb2068af46b4835c58bb3614922571827ec14f999c2cc8601");
const std::string note180 = noteOf("vexx", "1.8.0",
                                   "161015209ebf11a0176ffee817dd2f6de16d08646f19ecbfb0206025c7465c69"
                                   "855952e77d10365bae272b75f54e30639f258772ded56b177aa7946f7b1b8907");
const std::string note160 = noteOf("vexx", "1.6.0",
                                   "e37ea26323551e7d38a571b95092f3d6edb359d441d0acf35825ad8d4cb4ca98"
                                   "cf9f23e7938b9c8b0f704648f7608b1d33ac2dbaf57174c06532c55df0252308");
const std::string noteTest = noteOf("vexx", "1.7.0-TEST",
                                    "b3d164ca0812e8d68238ab2e5fae30c2511cfb8bcb26d1a8710c9523d72e8432"
                                    "bb74b3f1b7ddd0e529879856d3696203e9a7e7a1db953ba00478d8d53c32770f");
const std::string noteLink = noteOf("link", "1.7.0",
                                    "3e434f73f71f3d1c524a8a56913beb0ce0d0006ba4255957c2f4c2a74ec710ae"
                                    "c1b530a7854456f1b938ab1a2901569021d3a316eb70877a1d948fa1334fc506");

std::string fileOf() {
    std::string file(9000, '\0');
    for (size_t i = 0; i < file.size(); i++) {
        file[i] = static_cast<char>((i * 7) & 255U);
    }
    return file;
}

UpdatePlaces places(uint16_t port) {
    const std::string folder = (fs::temp_directory_path() / ("xs-update-" + std::to_string(getpid()))).string();
    fs::remove_all(folder);
    pages.clear();
    return {.name = "vexx",
            .version = "1.6.0",
            .folder = folder,
            .host = "127.0.0.1",
            .port = port,
            .loaderPort = 1,
            .key = arrayOf<32>(testKey)};
}

UpdateState lookAt(const UpdatePlaces &where) {
    Updater updater(where);
    updater.start();
    for (int i = 0; i < 1000; i++) {
        if (updater.state() != UpdateState::Checking && updater.state() != UpdateState::Loading) {
            break;
        }
        usleep(10'000);
    }
    return updater.state();
}

int lettingGo;
void letGo() {
    lettingGo++;
}
void asItIs(std::string & /*file*/) {}

} // namespace

TEST(knowsSignatures) {
    std::ifstream list("base/tests/loader/signatures.txt");
    std::string line;
    int count = 0;
    while (std::getline(list, line)) {
        std::istringstream words(line);
        std::string key;
        std::string text;
        std::string signature;
        std::getline(words, key, ' ');
        std::getline(words, text, ' ');
        std::getline(words, signature, ' ');
        const std::string bytes = fromHex(text);
        const auto good = arrayOf<64>(signature);
        CHECK(isSigned(bytes, good, arrayOf<32>(key)));
        CHECK(!isSigned(bytes + "x", good, arrayOf<32>(key)));
        auto wrong = good;
        wrong[static_cast<size_t>(count) % wrong.size()] ^= 4U;
        CHECK(!isSigned(bytes, wrong, arrayOf<32>(key)));
        auto other = arrayOf<32>(key);
        other[3] ^= 1U;
        CHECK(!isSigned(bytes, good, other));
        count++;
    }
    CHECK_EQUAL(count, 150); /* every length up to there */
    /* RFC 8032, 7.1, test 3 */
    CHECK(isSigned(fromHex("af82"),
                   arrayOf<64>("6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
                               "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"),
                   arrayOf<32>("fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025")));
    CHECK(!isSigned("", Signature{}, PublicKey{}));
}

TEST(comparesVersions) {
    CHECK(*Version::from("1.10.0") > *Version::from("1.9.9"));
    CHECK(*Version::from("1.6.0-TEST1") == *Version::from("1.6.0"));
    CHECK(*Version::from("2") > *Version::from("1.9.9"));
    for (const char *const wrong : {"", "x", "1..2", "1.2.3.4", "1.2.", "../1", "99999999999", "-1"}) {
        CHECK(!Version::from(wrong));
    }
}

TEST(onlyReadsItsOwnSignedNotes) {
    const PublicKey key = arrayOf<32>(testKey);
    const auto newest = readNewest(note170, "vexx", key);
    CHECK(newest && newest->version == "1.7.0" && newest->size == 9000);
    CHECK(!readNewest(noteLink, "vexx", key));
    CHECK(readNewest(noteLink, "link", key).has_value());
    CHECK(!readNewest(noteTest, "vexx", key));
    CHECK(!readNewest(note170, "vexx", UpdatePlaces{}.key)); /* somebody else's key */
    CHECK(!readNewest("", "vexx", key));
    CHECK(!readNewest("signature ", "vexx", key));
    for (size_t i = 0; i < note170.size(); i++) {
        std::string changed = note170;
        changed[i] = static_cast<char>(changed[i] ^ 1);
        CHECK(!readNewest(changed, "vexx", key));
        CHECK(!readNewest(note170.substr(0, i), "vexx", key));
    }
}

TEST(theUserCanSwitchUpdatesOff) {
    CHECK(wantsUpdates(""));
    CHECK(wantsUpdates("search_r3=1\nauto_update=1\n"));
    CHECK(!wantsUpdates("auto_update=0\n"));
    CHECK(!wantsUpdates("search_r3=1\nauto_update=0\nx=1\n"));
    CHECK(wantsUpdates("my_auto_update=0\n"));
}

TEST(loadsANewerVersionOnce) {
    Listener web(site);
    const UpdatePlaces where = places(web.port());
    pages["/update/vexx"] = note170;
    pages["/update/vexx/1.7.0.elf"] = fileOf();
    CHECK(lookAt(where) == UpdateState::Ready);
    CHECK(readFile((where.folder + "/1.7.0.elf").c_str()) == fileOf());
    CHECK_EQUAL(web.questions().size(), 2U);
    CHECK(web.questions()[0].find("Host: 127.0.0.1\r\n") != std::string::npos);
    CHECK(lookAt(where) == UpdateState::Ready);
    CHECK_EQUAL(web.questions().size(), 3U); /* only the note again */

    pages["/update/vexx"] = note180;
    pages["/update/vexx/1.8.0.elf"] = fileOf();
    CHECK(lookAt(where) == UpdateState::Ready);
    CHECK(fs::exists(where.folder + "/1.8.0.elf"));
    CHECK(!fs::exists(where.folder + "/1.7.0.elf"));

    pages["/update/vexx"] = note170; /* nobody can take it back with an old note */
    CHECK(lookAt(where) == UpdateState::Newest);
    CHECK(fs::exists(where.folder + "/1.8.0.elf"));
    fs::remove_all(where.folder);
}

TEST(nothingHappensWithoutSomethingNew) {
    Listener web(site);
    const UpdatePlaces where = places(web.port());
    CHECK(lookAt(where) == UpdateState::NoAnswer); /* no such page */
    pages["/update/vexx"] = note160;
    CHECK(lookAt(where) == UpdateState::Newest);
    pages["/update/vexx"] = noteLink;
    CHECK(lookAt(where) == UpdateState::NoAnswer);
    pages["/update/vexx"] = note170;
    CHECK(lookAt(where) == UpdateState::NoAnswer); /* the file is missing */
    std::string wrong = fileOf();
    wrong[4000] = 'x';
    pages["/update/vexx/1.7.0.elf"] = wrong;
    CHECK(lookAt(where) == UpdateState::NoAnswer);
    pages["/update/vexx/1.7.0.elf"] = fileOf() + "more";
    CHECK(lookAt(where) == UpdateState::NoAnswer);
    CHECK(!fs::exists(where.folder + "/newest.txt"));
    UpdatePlaces offline = where;
    offline.port = 1;
    CHECK(lookAt(offline) == UpdateState::NoAnswer);
    Listener mute(silent);
    offline.port = mute.port();
    CHECK(lookAt(offline) == UpdateState::NoAnswer);
    fs::remove_all(where.folder);
}

TEST(theFileStartsTheNewerOne) {
    Listener web(site);
    Listener console(silent, true);
    UpdatePlaces where = places(web.port());
    lettingGo = 0;
    CHECK(startNewer(where, asItIs, letGo) == NewerOne::None);
    pages["/update/vexx"] = note170;
    pages["/update/vexx/1.7.0.elf"] = fileOf();
    CHECK(lookAt(where) == UpdateState::Ready);
    CHECK(startNewer(where, asItIs, letGo) == NewerOne::Refused); /* nobody takes it */
    CHECK_EQUAL(lettingGo, 0);
    where.loaderPort = console.port();
    CHECK(startNewer(where, asItIs, letGo) == NewerOne::Started);
    CHECK_EQUAL(lettingGo, 1);
    CHECK_EQUAL(console.questions().size(), 1U);
    CHECK(console.questions()[0] == fileOf());

    /* The newer one does not start itself. */
    UpdatePlaces newer = where;
    newer.version = "1.7.0";
    CHECK(startNewer(newer, asItIs, letGo) == NewerOne::None);

    /* It works, so it may be started as often as the user likes. */
    for (int i = 0; i < 6; i++) {
        CHECK(startNewer(where, asItIs, letGo) == NewerOne::Started);
        const Trial trial(newer);
        trial.goesIntoTheGame();
        trial.works();
    }
    /* The user only gives up waiting for the game. */
    for (int i = 0; i < 6; i++) {
        CHECK(startNewer(where, asItIs, letGo) == NewerOne::Started);
        const Trial trial(newer);
    }
    /* And now the game goes down with it. */
    for (int i = 0; i < 3; i++) {
        CHECK(startNewer(where, asItIs, letGo) == NewerOne::Started);
        const Trial trial(newer);
        trial.goesIntoTheGame();
    }
    CHECK(startNewer(where, asItIs, letGo) == NewerOne::Broken);
    CHECK(lookAt(where) == UpdateState::Broken); /* until there is another one */
    pages["/update/vexx"] = note180;
    pages["/update/vexx/1.8.0.elf"] = fileOf();
    CHECK(lookAt(where) == UpdateState::Ready);
    CHECK(startNewer(where, asItIs, letGo) == NewerOne::Started);

    /* A file that was changed on the console is not started. */
    std::ofstream(where.folder + "/1.8.0.elf", std::ios::binary) << "something else";
    CHECK(startNewer(where, asItIs, letGo) == NewerOne::None);
    CHECK(lookAt(where) == UpdateState::Ready); /* but loaded again */
    CHECK(readFile((where.folder + "/1.8.0.elf").c_str()) == fileOf());
    fs::remove_all(where.folder);
}

/* A newer version that says it is an old one would start itself forever. */
TEST(aWrongVersionDoesNotStartItselfForever) {
    Listener web(site);
    Listener console(silent, true);
    UpdatePlaces where = places(web.port());
    where.loaderPort = console.port();
    pages["/update/vexx"] = note170;
    pages["/update/vexx/1.7.0.elf"] = fileOf();
    CHECK(lookAt(where) == UpdateState::Ready);
    int starts = 0;
    while (startNewer(where, asItIs, letGo) == NewerOne::Started && starts < 20) {
        starts++;
    }
    CHECK_EQUAL(starts, 3);
    fs::remove_all(where.folder);
}

TEST(readsPagesOnlyWhenTheyAreWhole) {
    static std::string answer;
    Listener web([](const std::string & /*question*/) { return answer; });
    const auto read = [&web](const std::string &text, size_t most = 100) {
        answer = text;
        return readPage("127.0.0.1", web.port(), "/", most);
    };
    CHECK(read("HTTP/1.1 200 OK\r\n\r\nhello") == "hello");
    CHECK(read("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello") == "hello");
    CHECK(!read("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nhello"));
    CHECK(!read("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n"));
    CHECK(!read("HTTP/1.1 301 Moved\r\nLocation: https://x\r\n\r\n"));
    CHECK(!read("HTTP/1.1 200 OK\r\n\r\nhello", 4));
    CHECK(!read("HTTP/1.1 200 OK\r\n"));
    CHECK(!read("hello"));
    CHECK(!read(""));
    CHECK(!read(std::string(100'000, 'x')));
    CHECK(!readPage("nobody.invalid", 80, "/", 100));
}
