#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/script_box.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

/* Reads the scripts of the user for the core, through the ScriptBox in the game. */
class ScriptFolder {
  public:
    ScriptFolder(const Process &process, uint64_t box, std::string folder);

    /* Every 50 ms or so. */
    void poll();

    static constexpr uint32_t pollsBetweenLooks = 20;

  private:
    /* What tells that a file is another one than before. */
    struct Entry {
        std::string name;
        int64_t size = 0;
        int64_t changed = 0; /* when, in nanoseconds */

        friend bool operator==(const Entry &a, const Entry &b) = default;
    };

    [[nodiscard]] std::vector<Entry> look() const;
    void read(uint32_t number);
    void watch();
    template <typename T> [[nodiscard]] bool write(size_t place, const T &value) const;

    Process process_;
    uint64_t box_;
    std::string folder_;
    std::vector<Entry> read_; /* the folder at the last reading */
    std::vector<Entry> seen_; /* and at the last look */
    uint32_t list_ = 0;
    uint32_t changes_ = 0;
    uint32_t polls_ = 0;
    bool hasTold_ = false; /* about a change since the last reading */
};

} // namespace ol::loader
