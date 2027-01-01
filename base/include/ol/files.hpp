#pragma once

#include "ol/types.hpp"

/*
 * Files on the console: the folder `files::xml` for maps, cars and outfits, `files::mods` for mods made for the PC, and
 * `files::looks` for looks of the picture. Each takes a moment, and one is done at a time:
 *
 *     readFile(FileFolder::Xml, "ramp.xml", 0, [](const FileAnswer &answer) {
 *         if (answer.result == FileResult::Done) {
 *             use(answer.bytes);
 *         }
 *     });
 */

namespace ol {

enum class FileFolder : uint8_t { Xml, Mods, Looks };

enum class FileResult : uint8_t { Done, NotThere, NotAllowed, Failed };

struct ListedFile {
    const char *name = ""; /* with its ending */
    uint32_t size = 0;
};

struct FileAnswer {
    FileResult result = FileResult::Failed;
    List<const uint8_t> bytes; /* until the next frame */
    uint32_t total = 0;        /* in the whole file */
};

using FilesListed = void (*)(List<const ListedFile> files);
using FileReady = void (*)(const FileAnswer &answer);

/* The most bytes of a file at once. */
inline constexpr uint32_t mostFileBytes = 0x100000;
/* Without the zero at the end. */
inline constexpr int32_t longestFileName = 63;

/* These return false while there is still something else to do. */

/* The files with an ending that fits the folder, sorted by name. The list is empty when it did not work. */
bool listFiles(FileFolder folder, FilesListed ready);

/* From `start` on, as much as there is room for. */
bool readFile(FileFolder folder, const char *name, uint32_t start, FileReady ready);

/* Makes the file or replaces it. Nothing that runs can be written, only the settings and notes of mods. */
bool writeFile(FileFolder folder, const char *name, List<const char> text, FileReady ready);

[[nodiscard]] bool isFileBusy();

} // namespace ol
