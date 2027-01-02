#include "ol_loader/update.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/update_box.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/web.hpp"
#include "xyralink/xl_crypto.h"

namespace ol::loader {

namespace {

constexpr size_t longestNote = 2048;
constexpr size_t largestFile = size_t{64} << 20U;
constexpr int mostTries = 3;

std::string notePath(const UpdatePlaces &places) {
    return places.folder + "/newest.txt";
}

std::string filePath(const UpdatePlaces &places, const std::string &version) {
    return places.folder + "/" + version + ".elf";
}

/* Which version was started how often, without having said that it works. */
std::string triesPath(const UpdatePlaces &places) {
    return places.folder + "/tries.txt";
}

/* Takes the line that starts with `name` and a space off the text. */
std::optional<std::string_view> takeLine(std::string_view &text, std::string_view name) {
    const size_t end = text.find('\n');
    if (end == std::string_view::npos || end <= name.size() || !text.starts_with(name) || text[name.size()] != ' ') {
        return std::nullopt;
    }
    const std::string_view value = text.substr(name.size() + 1, end - name.size() - 1);
    text.remove_prefix(end + 1);
    return value;
}

int digitOf(char letter) {
    constexpr int ten = 10;
    return letter >= '0' && letter <= '9' ? letter - '0' : letter >= 'a' && letter <= 'f' ? letter - 'a' + ten : -1;
}

template <size_t size> bool readHex(std::string_view text, std::array<uint8_t, size> &out) {
    constexpr int half = 16;
    if (text.size() != size * 2) {
        return false;
    }
    for (size_t i = 0; i < size; i++) {
        const int high = digitOf(text[2 * i]);
        const int low = digitOf(text[(2 * i) + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        out[i] = static_cast<uint8_t>((high * half) + low);
    }
    return true;
}

std::array<uint8_t, XL_HASH> hashOfFile(std::string_view file) {
    std::array<uint8_t, XL_HASH> out = {};
    xl_sha256 hash;
    xl_sha256_start(&hash);
    xl_sha256_add(&hash, file.data(), file.size());
    xl_sha256_end(&hash, out.data());
    return out;
}

bool isWhole(std::string_view file, const NewestFile &newest) {
    return file.size() == newest.size && hashOfFile(file) == newest.hash;
}

bool isNewer(const std::string &version, const std::string &than) {
    const auto one = Version::from(version);
    const auto other = Version::from(than);
    return one && other && *one > *other;
}

/* The version that is on the console already. */
std::optional<NewestFile> stored(const UpdatePlaces &places) {
    const auto note = readFile(notePath(places).c_str());
    return note ? readNewest(*note, places.name, places.key) : std::nullopt;
}

int triesOf(const UpdatePlaces &places, const std::string &version) {
    const auto text = readFile(triesPath(places).c_str());
    const std::string start = version + " ";
    return text && text->starts_with(start) ? std::atoi(text->c_str() + start.size()) : 0; // NOLINT(cert-err34-c)
}

bool writeTries(const UpdatePlaces &places, const std::string &version, int tries) {
    return replaceFile(triesPath(places), version + " " + std::to_string(tries) + "\n");
}

/* All but the newest one. */
void removeOthers(const UpdatePlaces &places, const std::string &version) {
    DIR *const folder = opendir(places.folder.c_str());
    if (!folder) {
        return;
    }
    while (const dirent *const entry = readdir(folder)) { // NOLINT(concurrency-mt-unsafe)
        const std::string name = entry->d_name;
        if (name.ends_with(".elf") && name != version + ".elf") {
            unlink((places.folder + "/" + name).c_str());
        }
    }
    closedir(folder);
}

} // namespace

std::optional<Version> Version::from(std::string_view text) {
    constexpr int32_t ten = 10;
    constexpr int32_t most = 9'999;
    Version version;
    size_t part = 0;
    bool hasDigit = false;
    for (const char letter : text.substr(0, text.find('-'))) {
        if (letter == '.' && hasDigit && part + 1 < version.parts.size()) {
            part++;
            hasDigit = false;
        } else if (letter >= '0' && letter <= '9' && version.parts[part] <= most) {
            version.parts[part] = (version.parts[part] * ten) + (letter - '0');
            hasDigit = true;
        } else {
            return std::nullopt;
        }
    }
    return hasDigit ? std::optional(version) : std::nullopt;
}

std::optional<NewestFile> readNewest(std::string_view text, std::string_view name, const PublicKey &key) {
    constexpr std::string_view last = "signature ";
    constexpr int decimal = 10;
    const size_t signedSize = text.rfind(last);
    if (text.size() > longestNote || signedSize == std::string_view::npos) {
        return std::nullopt;
    }
    std::string_view rest = text.substr(signedSize);
    const auto signature = takeLine(rest, "signature");
    Signature bytes;
    if (!signature || !readHex(*signature, bytes) || !isSigned(text.substr(0, signedSize), bytes, key)) {
        return std::nullopt;
    }
    std::string_view lines = text.substr(0, signedSize);
    const auto kind = takeLine(lines, "xyral-update");
    const auto menu = takeLine(lines, "name");
    const auto version = takeLine(lines, "version");
    const auto size = takeLine(lines, "size");
    const auto hash = takeLine(lines, "sha256");
    NewestFile newest;
    /* The version becomes part of a file name, so it has to be one. */
    if (!kind || *kind != "1" || !menu || *menu != name || !version || !Version::from(*version) ||
        version->find('-') != std::string_view::npos || version->size() >= sizeof UpdateBox::version || !size ||
        !hash || !readHex(*hash, newest.hash)) {
        return std::nullopt;
    }
    newest.version = *version;
    newest.size = std::strtoull(std::string(*size).c_str(), nullptr, decimal);
    return newest.size > 0 && newest.size <= largestFile ? std::optional(newest) : std::nullopt;
}

bool wantsUpdates(std::string_view settings) {
    constexpr std::string_view off = "auto_update=0";
    const size_t place = settings.find(off);
    return place == std::string_view::npos || (place != 0 && settings[place - 1] != '\n');
}

NewerOne startNewer(const UpdatePlaces &places, void (*prepare)(std::string &file), void (*letGo)()) {
    constexpr int patience = 5; /* seconds */
    constexpr size_t lastPart = 4096;
    const auto newest = stored(places);
    if (!newest || !isNewer(newest->version, places.version)) {
        return NewerOne::None;
    }
    auto file = readFile(filePath(places, newest->version).c_str());
    if (!file || !isWhole(*file, *newest)) {
        return NewerOne::None; /* and it is loaded once more */
    }
    const int tries = triesOf(places, newest->version);
    if (tries >= mostTries) {
        return NewerOne::Broken;
    }
    const Connection loader(Connection::open("127.0.0.1", places.loaderPort, patience));
    if (!loader.isOpen()) {
        return NewerOne::Refused;
    }
    /* Without this note it could be started forever, so it has to work. */
    if (!writeTries(places, newest->version, tries + 1)) {
        return NewerOne::Refused;
    }
    prepare(*file);
    const std::string_view bytes = *file;
    const size_t first = bytes.size() > lastPart ? bytes.size() - lastPart : 0;
    if (!loader.send(bytes.substr(0, first))) {
        return NewerOne::Refused;
    }
    letGo();
    if (!loader.send(bytes.substr(first))) {
        return NewerOne::Refused;
    }
    loader.endSending();
    char answer[64]; /* it closes the connection when it has everything, or says what the new one writes */
    static_cast<void>(loader.receive(answer, sizeof answer));
    return NewerOne::Started;
}

Trial::Trial(const UpdatePlaces &places) : places_(&places), tries_(triesOf(places, places.version)) {
    works();
}

void Trial::goesIntoTheGame() const {
    if (tries_ > 0) {
        static_cast<void>(writeTries(*places_, places_->version, tries_));
    }
}

void Trial::works() const {
    if (tries_ > 0) {
        unlink(triesPath(*places_).c_str());
    }
}

Updater::Updater(UpdatePlaces places) : shared_(std::make_shared<Shared>()) {
    shared_->places = std::move(places);
}

void Updater::start() {
    constexpr size_t stackSize = size_t{512} << 10U;
    auto *const given = new std::shared_ptr<Shared>(shared_); // NOLINT(cppcoreguidelines-owning-memory)
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attributes, stackSize);
    pthread_t thread = {};
    if (pthread_create(&thread, &attributes, run, given) != 0) {
        delete given; // NOLINT(cppcoreguidelines-owning-memory)
        shared_->state.store(UpdateState::NoAnswer, std::memory_order_release);
    }
    pthread_attr_destroy(&attributes);
}

void *Updater::run(void *given) {
    const std::unique_ptr<std::shared_ptr<Shared>> shared(static_cast<std::shared_ptr<Shared> *>(given));
    (*shared)->state.store(look(**shared), std::memory_order_release);
    return nullptr;
}

UpdateState Updater::look(Shared &shared) {
    const UpdatePlaces &places = shared.places;
    const auto note = readPage(places.host, places.port, "/update/" + places.name, longestNote);
    const auto newest = note ? readNewest(*note, places.name, places.key) : std::nullopt;
    if (!newest) {
        return UpdateState::NoAnswer;
    }
    if (!isNewer(newest->version, places.version)) {
        return UpdateState::Newest;
    }
    shared.version = newest->version;
    const auto before = stored(places);
    if (before && isNewer(before->version, newest->version)) {
        return UpdateState::Newest; /* an old note of the website, sent once more */
    }
    const std::string path = filePath(places, newest->version);
    if (const auto file = readFile(path.c_str()); before && before->version == newest->version && file &&
                                                  before->hash == newest->hash && isWhole(*file, *newest)) {
        return triesOf(places, newest->version) >= mostTries ? UpdateState::Broken : UpdateState::Ready;
    }
    shared.state.store(UpdateState::Loading, std::memory_order_release);
    const auto file =
        readPage(places.host, places.port, "/update/" + places.name + "/" + newest->version + ".elf", newest->size);
    if (!file || !isWhole(*file, *newest)) {
        return UpdateState::NoAnswer;
    }
    mkdir(places.folder.c_str(), 0777);
    if (!replaceFile(path, *file) || !replaceFile(notePath(places), *note)) {
        return UpdateState::NoAnswer;
    }
    unlink(triesPath(places).c_str());
    removeOthers(places, newest->version);
    return UpdateState::Ready;
}

} // namespace ol::loader
