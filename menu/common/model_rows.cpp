#include "common/model_rows.hpp"

#include "ol/pc_mod.hpp"

using namespace ol;

void writeNameOf(TextWriter &out, const CustomModel &model) {
    const VehicleInfo *const info =
        model.kind == CustomModel::Kind::Car ? infoOf(static_cast<VehicleModel>(model.hash)) : nullptr;
    out.append(info ? nameOf(*info) : model.model);
    if (model.pack[0] != '\0') {
        out.append(" (", model.pack, ")");
    }
}

bool canHaveModels() {
    return pcModSupport() != PcModSupport::HiddenCode;
}

bool ModelRows::isMeantToBeOn(const CustomModel &model) {
    return model.state == CustomModel::State::Waiting || model.state == CustomModel::State::On;
}

void ModelRows::write() {
    list_ = customModelList();
    rows_.clear();
    for (int32_t i = 0; i < customModelCount(); i++) {
        const CustomModel model = customModel(i);
        if (model.kind != kind_) {
            continue;
        }
        Row row = {.number = i, .isOn = isMeantToBeOn(model)};
        TextWriter label(row.label);
        writeNameOf(label, model);
        rows_.add(row);
    }
}

Item ModelRows::itemOf(const Row &row) {
    const CustomModel model = customModel(row.number);
    if (model.state == CustomModel::State::Refused) {
        return Info(row.label, nullptr).showing("can not be used").about(model.text);
    }
    return Toggle(row.label, const_cast<bool &>(row.isOn))
        .onChange(change)
        .with(&row)
        .about(model.text[0] != '\0' ? model.text : "Takes the place of the game's own one while it is on");
}

void ModelRows::change(const Item &item) {
    const Row &row = item.context<Row>();
    if (!switchCustomModel(row.number, row.isOn)) {
        showHelp("Not now. Try it again in a moment.");
    }
}

namespace modelItems {

Item lookAgain() {
    return Action("Look for new files", [] {
        lookForCustomModels();
        showHelp("Looking for files.");
    });
}

Item onlyCheck() {
    return Action("Only check the game", checkForCustomModels)
        .about("Looks whether all of this can work in your game, without changing anything");
}

Item result() {
    const char *const text = customModelsReport();
    return Info("Last result", nullptr)
        .showing(text[0] != '\0' ? "see below" : "none yet")
        .about(text[0] != '\0' ? text : "What the check says shows up here and in the log");
}

Item saved() {
    const char *const text = stockModelReport();
    return Info("Last saved", nullptr)
        .showing(isSavingStockModel() ? "saving..." : (text[0] != '\0' ? "see below" : "none yet"))
        .about(text[0] != '\0' ? text : "The files go into the folder export, next to the folders cars and clothes");
}

} // namespace modelItems
