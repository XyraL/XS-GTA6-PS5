#pragma once

#include "common/fixed_list.hpp"

/* Rows for the models that the user put on the console as files: one for each, to switch it on and off. */

class ModelRows {
  public:
    static constexpr int32_t most = 400;

    explicit constexpr ModelRows(ol::CustomModel::Kind kind) : kind_(kind) {}

    /* Writes them anew, such as after another look into the folder. */
    template <int32_t size> void addTo(FixedList<ol::Item, size> &rows) {
        write();
        first_ = rows.size();
        for (const Row &row : rows_) {
            rows.add(itemOf(row));
        }
    }

    /* The same rows with what is different now. */
    template <int32_t size> void refresh(FixedList<ol::Item, size> &rows) {
        for (int32_t i = 0; i < rows_.size() && first_ + i < rows.size(); i++) {
            Row &row = rows_[i];
            const ol::CustomModel model = ol::customModel(row.number);
            row.isOn = isMeantToBeOn(model);
            rows[first_ + i] = itemOf(row);
        }
    }

    [[nodiscard]] bool isEmpty() const { return rows_.isEmpty(); }

    /* Whether these are of a list that is gone. */
    [[nodiscard]] bool isOld() const { return list_ != ol::customModelList(); }

  private:
    struct Row {
        int32_t number = 0;
        bool isOn = false;
        char label[72] = {};
    };

    void write();
    [[nodiscard]] static ol::Item itemOf(const Row &row);
    static void change(const ol::Item &item);
    static bool isMeantToBeOn(const ol::CustomModel &model);

    ol::CustomModel::Kind kind_;
    uint32_t list_ = 0;
    int32_t first_ = 0;
    FixedList<Row, most> rows_;
};

/* What a model is called in the lists: the name of the vehicle or of the file, and the folder it is in. */
void writeNameOf(ol::TextWriter &out, const ol::CustomModel &model);

/* Whether this copy of the game can have other models at all. */
bool canHaveModels();

/* The rows below the models that both pages have. */
namespace modelItems {
inline constexpr ol::Item notPossible =
    ol::Info("Not possible in this copy", nullptr)
        .about("This only works with the PKG version of the game, not with a disc or store copy");
ol::Item lookAgain();
ol::Item onlyCheck();
ol::Item result();
ol::Item saved();
} // namespace modelItems
