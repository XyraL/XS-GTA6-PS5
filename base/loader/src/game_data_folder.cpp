#include "ol_loader/game_data_folder.hpp"

#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

bool isFolder(const std::string &path) {
    struct stat details = {};
    return stat(path.c_str(), &details) == 0 && S_ISDIR(details.st_mode);
}

bool isFile(const std::string &path) {
    struct stat details = {};
    return stat(path.c_str(), &details) == 0 && S_ISREG(details.st_mode);
}

bool isThere(const std::string &path) {
    struct stat details = {};
    return lstat(path.c_str(), &details) == 0;
}

} // namespace

GameDataFolder::GameDataFolder(std::unique_ptr<Mounts> mounts, std::string title, std::string record,
                               std::string sandboxes, std::string data)
    : mounts_(std::move(mounts)), title_(std::move(title)), record_(std::move(record)),
      sandboxes_(std::move(sandboxes)), data_(std::move(data)) {
    adopt();
}

/* Only what the file names, and only while that place shows the file itself and is protected, as ours are. */
void GameDataFolder::adopt() {
    const std::optional<std::string> place = readFile(record_.c_str());
    if (!place) {
        return;
    }
    const bool isInSandbox = place->starts_with(sandboxes_ + "/") && place->ends_with(data_);
    const std::string sandbox = isInSandbox ? place->substr(0, place->size() - data_.size()) : "";
    if (!isInSandbox || !isFile(sandbox + record_) || !mounts_->isReadOnly(*place)) {
        std::remove(record_.c_str()); /* the console restarted since */
        return;
    }
    log("data folder: the last loader left ", *place);
    place_ = *place;
    if (findSandbox() != sandbox) {
        close(); /* of a game that is gone */
    }
}

/* Such as PPSA01547_000. Empty when there is none, or more than one. */
std::string GameDataFolder::findSandbox() const {
    std::vector<std::string> found;
    if (DIR *const directory = opendir(sandboxes_.c_str())) {
        while (const dirent *const entry = readdir(directory)) {
            const std::string name = entry->d_name;
            const std::string path = sandboxes_ + "/" + name;
            if (!title_.empty() && name.starts_with(title_ + "_") && isFolder(path + "/app0")) {
                found.push_back(path);
            }
        }
        closedir(directory);
    }
    log("data folder: ", found.size(), " folders of the game in ", sandboxes_);
    return found.size() == 1 ? found.front() : "";
}

const char *GameDataFolder::open(const std::string &needed) {
    const std::string sandbox = findSandbox();
    if (sandbox.empty()) {
        return "The folder that the game runs in was not found";
    }
    const std::string place = sandbox + data_;
    const std::string neededPlace = sandbox + needed;
    if (!place_.empty() && place_ != place) {
        return "The folder of the game before is still there. Restart the console";
    }
    if (isFolder(neededPlace)) {
        if (!place_.empty() && !mounts_->isReadOnly(place)) {
            return "The data folder could not be protected from the game";
        }
        log("data folder: the game sees ", neededPlace, " already");
        return nullptr;
    }
    if (isThere(place)) {
        log("data folder: ", place, " is there, but without our files; it stays as it is");
        return "The game has another data folder, maybe from another mod loader";
    }
    return add(place, neededPlace);
}

/* Everything in the log before it is done, as a mistake here could take the whole console down. */
const char *GameDataFolder::add(const std::string &place, const std::string &neededPlace) {
    if (!replaceFile(record_, place)) {
        return "Nothing can be saved in the data folder";
    }
    log("data folder: making ", place);
    if (mkdir(place.c_str(), 0777) != 0) {
        std::remove(record_.c_str());
        return "The data folder could not be made for the game";
    }
    log("data folder: showing ", data_, " at ", place, ", only for reading");
    if (!mounts_->add(data_, place)) {
        rmdir(place.c_str());
        std::remove(record_.c_str());
        return "The console did not let the game see the data folder";
    }
    place_ = place;
    if (!mounts_->isReadOnly(place)) {
        log("data folder: it can be written to, so it goes again");
        close();
        return "The data folder could not be protected from the game";
    }
    if (!isFolder(neededPlace)) {
        log("data folder: ", neededPlace, " does not show up");
        close();
        return "The data folder did not show up in the game";
    }
    log("data folder: the game sees ", neededPlace);
    return nullptr;
}

/* The game may still hold files for a moment while it ends. */
void GameDataFolder::close() {
    constexpr int mostTries = 50;
    constexpr useconds_t pause = 100'000;
    if (place_.empty()) {
        return;
    }
    const std::string place = place_;
    log("data folder: taking ", place, " away");
    bool isGone = false;
    for (int i = 0; i < mostTries && !isGone; i++) {
        isGone = mounts_->remove(place);
        if (!isGone && i < mostTries - 1) {
            usleep(pause);
        }
    }
    if (!isGone) {
        log("data folder: ", place, " did not go; the next start of Vexx tries it again, or a restart of the console");
        return;
    }
    place_.clear();
    std::remove(record_.c_str());
    /* Only an empty folder can go this way. */
    log("data folder: ", rmdir(place.c_str()) == 0 || !isThere(place) ? "gone" : "gone, but its place is still there");
}

} // namespace ol::loader
