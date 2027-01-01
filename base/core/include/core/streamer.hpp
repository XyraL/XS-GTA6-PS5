#pragma once

#include "ol/types.hpp"

/*
 * The part of the game that loads models and textures while it runs. Everything it can load has a number, its index,
 * and a table says for each index which archive it is in and where: its handle. Files that are in no archive have a
 * list of their own, whose handles go into the same table. So a model of the user takes the place of one of the game
 * when the handle of their file is written there, as long as nobody uses the old one.
 *
 * Nothing here is called before look() found everything as expected, and nothing but replaceReading(), addFile() and
 * setHandle() changes anything in the game. Only from the game's own frames.
 */

namespace ol::streamer {

inline constexpr uint32_t none = 0xffffffff;

/* The number of a kind of file, which is its place in the game's list of modules. */
enum class FileKind : uint8_t { Drawable = 2, Fragment = 3, DrawableSet = 4, TextureSet = 5 };

/* The game looks names up by one of two hashes, depending on the kind of file. */
struct FileName {
    uint64_t hash = 0; /* hashOf */
    uint32_t key = 0;  /* textKeyOf, or 0 when only the hash is known */
};

/* From a name without its ending, or from the hash itself, such as 0x4892be1f9e76de37. */
FileName fileNameOf(const char *name);

/* Reads the game's data and compares it with what is known. Returns what is wrong, or nullptr. Logs what it finds. */
const char *look();

/* Where something of the game is, or none. */
uint32_t findFile(FileKind kind, const FileName &name);

/* Whether it is a resource that comes from somewhere. */
bool isUsable(uint32_t index);

/* In memory, or asked for. */
bool isLoaded(uint32_t index);
bool isAskedFor(uint32_t index);

/* Whether the game can take it out of memory, which it cannot while somebody uses it. */
bool canDrop(uint32_t index);
void drop(uint32_t index);

uint32_t handleOf(uint32_t index);
void setHandle(uint32_t index, uint32_t handle);

/* Whether a handle is one of the list of files outside the archives. */
constexpr bool isOutside(uint32_t handle) {
    return handle >> 16U == 0;
}

/* What the game has to know about a file before it opens it: the words from its start, its size and its time. */
struct FileHead {
    uint32_t flags = 0;
    uint32_t system = 0;
    uint32_t graphics = 0;
    uint64_t size = 0;
    int64_t changed = 0; /* in seconds since 1970 */
};

/* Makes the game take care with files outside its archives: it reads all of them, and only when there is room in
 * memory. `path` is any file there. Returns what is wrong, or nullptr. */
const char *replaceReading(const char *path);

/* Puts a file on the list and returns its handle, or none. The path must stay where it is for good. */
uint32_t addFile(const char *path, const FileHead &head);

/* The same file with other contents. Only while it is not in use. */
bool changeFile(uint32_t handle, const char *path, const FileHead &head);

/* Where the game can use a file that was added. Returns what is wrong, or nullptr. */
const char *findPlace(uint32_t handle, FileKind kind, const FileName &name, uint32_t &index);

/* A file of the game, to read it as it is in its archive. */
class StockFile {
  public:
    /* Returns what is wrong, or nullptr. */
    const char *open(uint32_t handle);

    [[nodiscard]] uint32_t system() const { return system_; }
    [[nodiscard]] uint32_t graphics() const { return graphics_; }

    /* Of its contents, without anything in front. */
    [[nodiscard]] uint64_t size() const;

    /* Up to 64 KB at once. */
    bool read(uint64_t at, uint8_t *to, uint32_t size) const;

    /* A single model has its own name in it, such as "vest_000.#dr". Cuts off what is behind the first dot. */
    bool readName(List<char> out) const;

    static constexpr uint32_t mostAtOnce = 0x10000;

  private:
    uintptr_t reader_ = 0;
    uintptr_t file_ = 0;
    uint64_t start_ = 0;
    uint32_t system_ = 0;
    uint32_t graphics_ = 0;
};

} // namespace ol::streamer
