#pragma once

#include <memory>
#include <string>

namespace ol::loader {

/* What the system does for GameDataFolder. */
class Mounts {
  public:
    Mounts() = default;
    virtual ~Mounts() = default;
    Mounts(const Mounts &) = delete;
    Mounts &operator=(const Mounts &) = delete;

    /* Shows a folder at another place too, only for reading. */
    virtual bool add(const std::string &folder, const std::string &place) = 0;
    /* Returns false while somebody still uses it. */
    virtual bool remove(const std::string &place) = 0;
    [[nodiscard]] virtual bool isReadOnly(const std::string &place) = 0;
};

std::unique_ptr<Mounts> systemMounts();

/*
 * Lets the game see /data, which is not among the folders that the system gives it. Nothing is done before open(), and
 * all of it is undone by close() or at the end. A folder that is there already stays as it is.
 *
 * While it is open, a file says where. Should the loader end too early, the next one finds that file and takes care of
 * what was left.
 */
class GameDataFolder {
  public:
    /* `record` is that file, in the data folder. `sandboxes` is where the system keeps the folders of each title. */
    GameDataFolder(std::unique_ptr<Mounts> mounts, std::string title, std::string record,
                   std::string sandboxes = "/mnt/sandbox", std::string data = "/data");
    ~GameDataFolder() { close(); }
    GameDataFolder(const GameDataFolder &) = delete;
    GameDataFolder &operator=(const GameDataFolder &) = delete;

    /* `needed` is a folder in the data folder that the game has to see then. Returns what is wrong, or nullptr. */
    const char *open(const std::string &needed);
    void close();

  private:
    void adopt();
    [[nodiscard]] std::string findSandbox() const;
    [[nodiscard]] const char *add(const std::string &place, const std::string &neededPlace);

    std::unique_ptr<Mounts> mounts_;
    std::string title_;
    std::string record_;
    std::string sandboxes_;
    std::string data_;
    std::string place_; /* that is ours, or empty */
};

} // namespace ol::loader
