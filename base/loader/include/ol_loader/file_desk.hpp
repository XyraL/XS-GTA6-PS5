#pragma once

#include <array>
#include <string>
#include <string_view>

#include "core/file_box.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

/* Reads and writes files for the core, through the FileBox in the game. Only in its own folders, and only those with a
 * known ending. */
class FileDesk {
  public:
    /* One for each FileBox::Folder, in the same order. */
    using Folders = std::array<std::string, FileBox::folderCount>;

    FileDesk(const Process &process, uint64_t box, Folders folders);

    /* Every 50 ms or so. */
    void poll();

  private:
    [[nodiscard]] FileBox::Answer list(FileBox::Folder folder);
    [[nodiscard]] FileBox::Answer read(const std::string &path, uint32_t start);
    [[nodiscard]] FileBox::Answer save(const std::string &path, uint32_t size) const;
    template <typename T> [[nodiscard]] bool write(size_t place, const T &value) const;
    [[nodiscard]] const std::string &pathOf(FileBox::Folder folder) const;

    Process process_;
    uint64_t box_;
    Folders folders_;
    uint32_t size_ = 0;
    uint32_t total_ = 0;
};

/* Whether a file may be read from that folder, or written into it. Never for a folder that does not exist. */
bool isFileFor(FileBox::Folder folder, std::string_view name);
bool mayWrite(FileBox::Folder folder, std::string_view name);

/* Whether there is a mod in it. */
bool hasMods(const std::string &folder);

} // namespace ol::loader
