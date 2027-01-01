#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/model_box.hpp"
#include "ol_loader/game.hpp"
#include "ol_loader/game_data_folder.hpp"

namespace ol::loader {

/* Finds the user's models for the core and does what only the loader can do for them, through the ModelBox in the game.
 * Until the core asks for something, it only looks whether there are any. */
class ModelFolder {
  public:
    struct Places {
        std::string cars;
        std::string clothes;
        std::string exported; /* files of the game that the user wants to have */
        std::string memory;   /* a file with what was on */
    };

    /* `dataFolder` is what lets the game see the files. */
    ModelFolder(const Game &game, uint64_t box, Places places, GameDataFolder &dataFolder);

    /* Every 50 ms or so. */
    void poll();

    static constexpr uint32_t pollsBetweenLooks = 20;

  private:
    void answer(ModelBox::Act act);
    [[nodiscard]] bool list();
    [[nodiscard]] bool check();
    [[nodiscard]] bool mount();
    [[nodiscard]] bool look() const;
    [[nodiscard]] bool remember() const;
    [[nodiscard]] bool save() const;
    void watch() const;
    [[nodiscard]] bool refuse(const char *reason) const;
    [[nodiscard]] std::optional<std::string> textInRoom() const;
    template <typename T> [[nodiscard]] bool write(size_t place, const T &value) const;
    template <typename T> [[nodiscard]] T read(size_t place) const;

    Game game_;
    uint64_t box_;
    Places places_;
    GameDataFolder *dataFolder_;
    std::vector<ModelBox::Set> sets_; /* as listed */
    uint32_t polls_ = 0;
};

/* The model that a file belongs to, and which of its files it is. */
struct ModelFileName {
    std::string model; /* in small letters */
    int32_t file = 0;
    bool isForOthers = false; /* than this console */
};
std::optional<ModelFileName> modelFileOf(ModelBox::Kind kind, std::string_view name);

/* All models in a folder and in the folders in it. */
std::vector<ModelBox::Set> modelsIn(const std::string &folder, ModelBox::Kind kind);

/* Looks at the start of a file and its size. */
ModelBox::Problem lookAtModel(ModelBox::File &file, ModelBox::Kind kind, int32_t index);

} // namespace ol::loader
