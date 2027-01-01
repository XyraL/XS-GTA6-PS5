#include "ol_loader/file_desk.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <span>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>

#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

char lower(char letter) {
    return static_cast<char>(std::tolower(static_cast<uint8_t>(letter)));
}

bool endsWith(std::string_view name, std::string_view ending) {
    return name.size() > ending.size() && std::ranges::equal(name.substr(name.size() - ending.size()), ending,
                                                             [](char a, char b) { return lower(a) == b; });
}

/* No way out of the folder, and nothing that is hidden. */
bool isPlainName(std::string_view name) {
    return !name.empty() && name.size() < size_t{FileBox::nameSize} && name.front() != '.' &&
           std::ranges::none_of(name, [](char letter) {
               return letter == '/' || letter == '\\' || letter == ':' || static_cast<uint8_t>(letter) < ' ';
           });
}

using Endings = std::span<const std::string_view>;

constexpr std::string_view xmlEndings[] = {".xml"};
constexpr std::string_view modEndings[] = {".asi", ".dll"};
constexpr std::string_view noteEndings[] = {".ini", ".txt", ".log"};
constexpr std::string_view lookEndings[] = {".ini"};

/* What may be in a folder. */
struct Rule {
    Endings written; /* by the menu too */
    Endings onlyRead;
};

/* One for each FileBox::Folder. */
constexpr std::array<Rule, FileBox::folderCount> rules = {{
    {.written = xmlEndings, .onlyRead = {}},
    {.written = noteEndings, .onlyRead = modEndings},
    {.written = lookEndings, .onlyRead = {}},
}};

/* It comes from the game, so it may be anything. */
bool isFolder(FileBox::Folder folder) {
    return static_cast<uint32_t>(folder) < FileBox::folderCount;
}

const Rule &ruleOf(FileBox::Folder folder) {
    return rules[static_cast<uint32_t>(folder)];
}

bool hasEnding(std::string_view name, Endings endings) {
    return isPlainName(name) &&
           std::ranges::any_of(endings, [name](std::string_view ending) { return endsWith(name, ending); });
}

std::vector<FileBox::Listed> filesIn(const std::string &folder, FileBox::Folder kind) {
    std::vector<FileBox::Listed> files;
    if (DIR *const directory = opendir(folder.c_str())) {
        while (const dirent *const file = readdir(directory)) {
            const std::string name = file->d_name;
            struct stat details = {};
            if (isFileFor(kind, name) && stat((folder + "/" + name).c_str(), &details) == 0 &&
                S_ISREG(details.st_mode)) {
                FileBox::Listed &added = files.emplace_back();
                std::ranges::copy(name, added.name);
                added.size = static_cast<uint32_t>(std::min<int64_t>(details.st_size, UINT32_MAX));
            }
        }
        closedir(directory);
    }
    std::ranges::sort(files, [](const FileBox::Listed &a, const FileBox::Listed &b) {
        return std::ranges::lexicographical_compare(std::string_view(a.name), std::string_view(b.name),
                                                    [](char x, char y) { return lower(x) < lower(y); });
    });
    return files;
}

struct CloseFile {
    void operator()(FILE *file) const { std::fclose(file); }
};

} // namespace

bool isFileFor(FileBox::Folder folder, std::string_view name) {
    return mayWrite(folder, name) || (isFolder(folder) && hasEnding(name, ruleOf(folder).onlyRead));
}

bool mayWrite(FileBox::Folder folder, std::string_view name) {
    return isFolder(folder) && hasEnding(name, ruleOf(folder).written);
}

bool hasMods(const std::string &folder) {
    return std::ranges::any_of(filesIn(folder, FileBox::Folder::Mods),
                               [](const FileBox::Listed &file) { return hasEnding(file.name, modEndings); });
}

FileDesk::FileDesk(const Process &process, uint64_t box, Folders folders)
    : process_(process), box_(box), folders_(std::move(folders)) {
    for (const std::string &folder : folders_) {
        mkdir(folder.c_str(), 0777);
    }
}

template <typename T> bool FileDesk::write(size_t place, const T &value) const {
    return process_.write(box_ + place, bytesOf(value));
}

const std::string &FileDesk::pathOf(FileBox::Folder folder) const {
    return folders_[static_cast<uint32_t>(folder)];
}

void FileDesk::poll() {
    const auto asked = process_.read<uint32_t>(box_ + offsetof(FileBox, asked));
    const auto done = process_.read<uint32_t>(box_ + offsetof(FileBox, done));
    if (!asked || !done || *asked == *done) {
        return;
    }
    const auto folder = process_.read<FileBox::Folder>(box_ + offsetof(FileBox, folder)).value_or(FileBox::Folder::Xml);
    const auto act = process_.read<FileBox::Act>(box_ + offsetof(FileBox, act)).value_or(FileBox::Act::None);
    auto letters = process_.read<std::array<char, FileBox::nameSize>>(box_ + offsetof(FileBox, name));
    const auto start = process_.read<uint32_t>(box_ + offsetof(FileBox, start)).value_or(0);
    const auto size = process_.read<uint32_t>(box_ + offsetof(FileBox, size)).value_or(0);
    std::string name;
    if (letters) {
        letters->back() = '\0';
        name = letters->data();
    }
    const std::string path = isFolder(folder) ? pathOf(folder) + "/" + name : "no folder";

    size_ = 0;
    total_ = 0;
    FileBox::Answer answer = FileBox::Answer::NotAllowed;
    if (act == FileBox::Act::List && isFolder(folder)) {
        answer = list(folder);
    } else if (act == FileBox::Act::Read && isFileFor(folder, name)) {
        answer = read(path, start);
    } else if (act == FileBox::Act::Write && mayWrite(folder, name)) {
        answer = save(path, size);
    }
    if (answer != FileBox::Answer::Done) {
        log("files: ", path.c_str(), " did not work (", static_cast<int>(answer), ")");
    }
    if (write(offsetof(FileBox, size), size_) && write(offsetof(FileBox, total), total_) &&
        write(offsetof(FileBox, answer), answer)) {
        static_cast<void>(write(offsetof(FileBox, done), *asked)); /* the next time will do */
    }
}

FileBox::Answer FileDesk::list(FileBox::Folder folder) {
    std::vector<FileBox::Listed> files = filesIn(pathOf(folder), folder);
    if (files.size() > size_t{FileBox::mostListed}) {
        log("files: only the first ", int{FileBox::mostListed}, " of ", files.size(), " are used");
        files.resize(size_t{FileBox::mostListed});
    }
    const Bytes bytes(reinterpret_cast<const uint8_t *>(files.data()), files.size() * sizeof(FileBox::Listed));
    if (!files.empty() && !process_.write(box_ + offsetof(FileBox, room), bytes)) {
        return FileBox::Answer::Failed;
    }
    size_ = static_cast<uint32_t>(bytes.size());
    total_ = static_cast<uint32_t>(files.size());
    return FileBox::Answer::Done;
}

FileBox::Answer FileDesk::read(const std::string &path, uint32_t start) {
    const std::unique_ptr<FILE, CloseFile> file(std::fopen(path.c_str(), "rb"));
    if (!file) {
        return FileBox::Answer::NotThere;
    }
    struct stat details = {};
    if (stat(path.c_str(), &details) != 0 || !S_ISREG(details.st_mode) || details.st_size > int64_t{INT32_MAX}) {
        return FileBox::Answer::Failed;
    }
    const auto total = static_cast<uint32_t>(details.st_size);
    std::vector<uint8_t> bytes(std::min(total - std::min(start, total), uint32_t{FileBox::roomSize}));
    if (std::fseek(file.get(), static_cast<long>(start), SEEK_SET) != 0 ||
        std::fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size() ||
        (!bytes.empty() && !process_.write(box_ + offsetof(FileBox, room), bytes))) {
        return FileBox::Answer::Failed;
    }
    size_ = static_cast<uint32_t>(bytes.size());
    total_ = total;
    return FileBox::Answer::Done;
}

FileBox::Answer FileDesk::save(const std::string &path, uint32_t size) const {
    if (size > FileBox::roomSize) {
        return FileBox::Answer::NotAllowed;
    }
    std::string text(size, '\0');
    if (size != 0 &&
        !process_.readBytes(box_ + offsetof(FileBox, room), {reinterpret_cast<uint8_t *>(text.data()), text.size()})) {
        return FileBox::Answer::Failed;
    }
    if (!replaceFile(path, text)) {
        return FileBox::Answer::Failed;
    }
    log("files: saved ", path.c_str(), " (", size, " bytes)");
    return FileBox::Answer::Done;
}

} // namespace ol::loader
