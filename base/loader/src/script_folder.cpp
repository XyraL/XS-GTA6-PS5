#include "ol_loader/script_folder.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>

#include <dirent.h>
#include <sys/stat.h>

#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

constexpr std::string_view ending = ".lua";

bool isSameText(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<uint8_t>(x)) == std::tolower(static_cast<uint8_t>(y));
    });
}

bool isScript(std::string_view name) {
    return !name.starts_with('.') && name.size() > ending.size() &&
           isSameText(name.substr(name.size() - ending.size()), ending);
}

/* Without the ending. A letter that does not fit whole is left out. */
void copyName(char (&out)[ScriptBox::nameSize], const std::string &file) {
    const auto isInsideLetter = [](char byte) { return (static_cast<uint8_t>(byte) & 0xc0U) == 0x80; };
    size_t length = file.size() - ending.size();
    if (length >= sizeof out) {
        length = sizeof out - 1;
        while (length > 0 && isInsideLetter(file[length])) {
            length--;
        }
    }
    std::copy_n(file.begin(), length, out);
    out[length] = '\0';
}

} // namespace

ScriptFolder::ScriptFolder(const Process &process, uint64_t box, std::string folder)
    : process_(process), box_(box), folder_(std::move(folder)) {
    mkdir(folder_.c_str(), 0777);
}

template <typename T> bool ScriptFolder::write(size_t place, const T &value) const {
    return process_.write(box_ + place, bytesOf(value));
}

void ScriptFolder::poll() {
    const auto wanted = process_.read<uint32_t>(box_ + offsetof(ScriptBox, wanted));
    if (!wanted) {
        return;
    }
    if (list_ != *wanted) {
        read(*wanted);
    } else if (polls_++ % pollsBetweenLooks == 0) {
        watch();
    }
}

std::vector<ScriptFolder::Entry> ScriptFolder::look() const {
    std::vector<Entry> entries;
    if (DIR *const directory = opendir(folder_.c_str())) {
        while (const dirent *const file = readdir(directory)) {
            const std::string name = file->d_name;
            struct stat details = {};
            if (!isScript(name) || stat((folder_ + "/" + name).c_str(), &details) != 0 || !S_ISREG(details.st_mode)) {
                continue;
            }
            constexpr int64_t second = 1'000'000'000;
            entries.push_back({
                .name = name,
                .size = details.st_size,
                .changed = (int64_t{details.st_mtim.tv_sec} * second) + details.st_mtim.tv_nsec,
            });
        }
        closedir(directory);
    }
    std::ranges::sort(entries, [](const Entry &a, const Entry &b) {
        return std::ranges::lexicographical_compare(a.name, b.name, [](char x, char y) {
            return std::tolower(static_cast<uint8_t>(x)) < std::tolower(static_cast<uint8_t>(y));
        });
    });
    return entries;
}

/* A file may still be on its way to the console, so a change counts once the folder stays the same for a while. */
void ScriptFolder::watch() {
    std::vector<Entry> now = look();
    const bool isStill = now == seen_;
    seen_ = std::move(now);
    if (isStill && !hasTold_ && seen_ != read_) {
        hasTold_ = write(offsetof(ScriptBox, changes), changes_ + 1);
        changes_ += hasTold_ ? 1 : 0;
    }
}

void ScriptFolder::read(uint32_t number) {
    std::vector<Entry> entries = look();
    if (entries.size() > ScriptBox::mostScripts) {
        log("scripts: only the first ", int{ScriptBox::mostScripts}, " of ", entries.size(), " are used");
    }
    std::vector<ScriptBox::File> files(ScriptBox::mostScripts);
    std::string text;
    const auto count = static_cast<uint32_t>(std::min(entries.size(), files.size()));
    for (uint32_t i = 0; i < count; i++) {
        ScriptBox::File &file = files[i];
        copyName(file.name, entries[i].name);
        file.start = static_cast<uint32_t>(text.size());
        if (entries[i].size > int64_t{ScriptBox::mostText}) {
            file.problem = ScriptBox::Problem::TooLarge;
            continue;
        }
        const std::optional<std::string> script = readFile((folder_ + "/" + entries[i].name).c_str());
        if (!script || script->size() > ScriptBox::mostText) {
            file.problem = script ? ScriptBox::Problem::TooLarge : ScriptBox::Problem::NotReadable;
        } else if (script->size() > ScriptBox::textSize - text.size()) {
            file.problem = ScriptBox::Problem::NoRoom;
        } else {
            file.size = static_cast<uint32_t>(script->size());
            text += *script;
        }
    }
    const Bytes fileBytes(reinterpret_cast<const uint8_t *>(files.data()), files.size() * sizeof(ScriptBox::File));
    const Bytes textBytes(reinterpret_cast<const uint8_t *>(text.data()), text.size());
    if (process_.write(box_ + offsetof(ScriptBox, files), fileBytes) &&
        (text.empty() || process_.write(box_ + offsetof(ScriptBox, text), textBytes)) &&
        write(offsetof(ScriptBox, count), count) && write(offsetof(ScriptBox, list), number)) {
        log("scripts: ", count, " in ", folder_.c_str());
        list_ = number;
        read_ = entries;
        seen_ = std::move(entries);
        hasTold_ = false;
    }
}

} // namespace ol::loader
