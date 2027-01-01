#include "ol/files.hpp"

#include "core/file_box.hpp"
#include "core/files.hpp"
#include "core/host.hpp"
#include "ol/game.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

static_assert(mostFileBytes == FileBox::roomSize);
static_assert(longestFileName + 1 == FileBox::nameSize);
static_assert(static_cast<uint32_t>(FileFolder::Looks) == static_cast<uint32_t>(FileBox::Folder::Looks));
static_assert(static_cast<uint32_t>(FileFolder::Looks) + 1 == FileBox::folderCount);
static_assert(static_cast<uint32_t>(FileResult::Failed) == static_cast<uint32_t>(FileBox::Answer::Failed));

constexpr uint32_t patience = 300; /* ticks, for a loader that is gone */

FilesListed listed;
FileReady ready;
bool isWaiting;
uint32_t askedAt;
ListedFile names[FileBox::mostListed];

FileBox &box() {
    return host()->shared->files;
}

bool ask(FileBox::Act act, FileFolder folder, const char *name, uint32_t start, uint32_t size) {
    if (textLength(name) > static_cast<size_t>(longestFileName)) {
        return false;
    }
    box().act = act;
    box().folder = static_cast<FileBox::Folder>(folder);
    copyText(box().name, name);
    box().start = start;
    box().size = size;
    box().total = 0;
    __atomic_store_n(&box().asked, box().asked + 1, __ATOMIC_RELEASE);
    isWaiting = true;
    askedAt = tickNumber();
    return true;
}

void answerList(bool isDone) {
    const auto *const files = reinterpret_cast<FileBox::Listed *>(box().room);
    const uint32_t there = isDone && box().answer == FileBox::Answer::Done ? box().total : 0;
    const auto used = static_cast<int32_t>(there < uint32_t{FileBox::mostListed} ? there : FileBox::mostListed);
    for (int32_t i = 0; i < used; i++) {
        names[i] = {.name = files[i].name, .size = files[i].size};
    }
    listed({names, used});
}

void answerFile(bool isDone) {
    if (!isDone || box().size > FileBox::roomSize) {
        ready({});
        return;
    }
    const bool hasBytes = box().act == FileBox::Act::Read && box().answer == FileBox::Answer::Done;
    ready({.result = static_cast<FileResult>(box().answer),
           .bytes = {box().room, hasBytes ? static_cast<int32_t>(box().size) : 0},
           .total = box().total});
}

} // namespace

void updateFiles() {
    if (!isWaiting) {
        return;
    }
    const bool isDone = __atomic_load_n(&box().done, __ATOMIC_ACQUIRE) == box().asked;
    if (!isDone && tickNumber() - askedAt < patience) {
        return;
    }
    isWaiting = false; /* before the answer, which may ask for the next one */
    if (box().act == FileBox::Act::List) {
        answerList(isDone);
    } else {
        answerFile(isDone);
    }
}

void resetFiles() {
    isWaiting = false;
}

bool isFileBusy() {
    return isWaiting || __atomic_load_n(&box().done, __ATOMIC_ACQUIRE) != box().asked;
}

bool listFiles(FileFolder folder, FilesListed done) {
    if (isFileBusy()) {
        return false;
    }
    listed = done;
    return ask(FileBox::Act::List, folder, "", 0, 0);
}

bool readFile(FileFolder folder, const char *name, uint32_t start, FileReady done) {
    if (isFileBusy()) {
        return false;
    }
    ready = done;
    return ask(FileBox::Act::Read, folder, name, start, 0);
}

bool writeFile(FileFolder folder, const char *name, List<const char> text, FileReady done) {
    if (isFileBusy() || static_cast<uint32_t>(text.size()) > FileBox::roomSize) {
        return false;
    }
    __builtin_memcpy(box().room, text.begin(), static_cast<size_t>(text.size()));
    ready = done;
    return ask(FileBox::Act::Write, folder, name, 0, static_cast<uint32_t>(text.size()));
}

} // namespace ol
