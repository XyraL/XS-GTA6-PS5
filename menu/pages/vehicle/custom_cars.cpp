#include "vehicle/custom_cars.hpp"

#include "common/game_lists.hpp"
#include "common/model_rows.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

/* --- From a file to a car on the street ------------------------------------------------------------ */

/* Switches a car on and spawns it as soon as the game has it. Says on the screen what it waits for. */
class Delivery {
  public:
    static constexpr uint32_t checkedEvery = 5; /* ticks */

    void start(const CustomModel &model) {
        *this = {};
        isWanted_ = true;
        since_ = tickNumber();
        copyText(pack_, model.pack);
        copyText(model_, model.model);
        update();
    }

    /* The same with a car of the game itself: if that one works, any other one that does not is to blame itself. */
    void startTest() {
        *this = {};
        isWanted_ = true;
        isTest_ = true;
        copyText(pack_, savedPack);
        copyText(model_, testCar);
        look();
    }

    void stop() { isWanted_ = false; }

    /* Some times in a second. */
    void update() {
        if (!isWanted_) {
            return;
        }
        if (isSavingStockModel()) {
            hasToLook_ = true;
            return;
        }
        if (hasToLook_) {
            hasToLook_ = false;
            look();
        }
        if (static_cast<int32_t>(customModelList() - list_) < 0) {
            return;
        }
        const int32_t number = find();
        if (number < 0) {
            findNone();
            return;
        }
        const CustomModel model = customModel(number);
        switch (model.state) {
        case CustomModel::State::Off:
            if (hasSwitched_) { /* and it went off again */
                end(model.text[0] != '\0' ? model.text : "It went off again. loader.log says more.");
            } else if (switchCustomModel(number, true)) {
                hasSwitched_ = true;
                since_ = tickNumber();
            }
            break;
        case CustomModel::State::Waiting:
            hasSwitched_ = true;
            tellWhyItWaits(model);
            break;
        case CustomModel::State::Leaving:
            switchCustomModel(number, true);
            break;
        case CustomModel::State::On:
            spawnVehicle(static_cast<VehicleModel>(model.hash));
            end(isTest_ ? "This Cypher came from a file. If it looks normal, your own cars can work." : nullptr);
            break;
        case CustomModel::State::Refused:
            end(model.text);
            break;
        }
    }

  private:
    static constexpr const char *savedPack = "saved from the game";
    static constexpr const char *testCar = "cypher";

    void look() {
        lookForCustomModels();
        list_ = customModelList() + 1;
    }

    [[nodiscard]] int32_t find() const {
        for (int32_t i = 0; i < customModelCount(); i++) {
            const CustomModel model = customModel(i);
            if (model.kind == CustomModel::Kind::Car && sameText(model.model, model_) && sameText(model.pack, pack_)) {
                return i;
            }
        }
        return -1;
    }

    void findNone() {
        if (isTest_ && !hasSaved_) {
            hasSaved_ = true;
            hasToLook_ = true;
            saveStockModel(CustomModel::Kind::Car, testCar);
            showHelp("Saving the game's own Cypher first. This takes some seconds.");
        } else {
            end(isTest_ ? stockModelReport() : "This car is not there any more.");
        }
    }

    void tellWhyItWaits(const CustomModel &model) {
        constexpr uint32_t soon = 60; /* ticks */
        constexpr uint32_t between = 450;
        const uint32_t waited = tickNumber() - since_;
        if (waited >= soon && (waited - soon) % between < checkedEvery) {
            showHelp(model.text);
        }
    }

    void end(const char *text) {
        isWanted_ = false;
        if (text && *text != '\0') {
            showHelp(text);
        }
    }

    bool isWanted_ = false;
    bool isTest_ = false;
    bool hasSaved_ = false;
    bool hasSwitched_ = false;
    bool hasToLook_ = false;
    uint32_t list_ = 0; /* the first one that counts */
    uint32_t since_ = 0;
    char pack_[64] = {};
    char model_[64] = {};
};

Delivery delivery;

/* --- Spawning them ------------------------------------------------------------------------------------ */

struct Spawnable {
    int32_t number = 0;
    char label[72] = {};
};

FixedList<Spawnable, ModelRows::most> spawnable;
FixedList<Item, ModelRows::most + 1> spawnRows;
uint32_t spawnList; /* the one that the rows are from */

void openSpawn(const Page &page);

Page spawnOwnPage = {.title = "Spawn your cars", .opened = openSpawn};

Item spawnRow(const Spawnable &car) {
    const CustomModel model = customModel(car.number);
    if (model.state == CustomModel::State::Refused) {
        return Info(car.label, nullptr).showing("can not be used").about(model.text);
    }
    return Action(car.label,
                  [](const Item &item) {
                      const CustomModel chosen = customModel(item.context<Spawnable>().number);
                      delivery.start(chosen);
                  })
        .with(&car)
        .icon(icons::carSport)
        .about(model.state == CustomModel::State::On ? "Puts it in front of you"
                                                     : "Switches it on first, and puts it in front of you then");
}

void openSpawn(const Page & /*page*/) {
    spawnable.clear();
    spawnRows.clear();
    spawnList = customModelList();
    for (int32_t i = 0; i < customModelCount(); i++) {
        const CustomModel model = customModel(i);
        if (model.kind != CustomModel::Kind::Car) {
            continue;
        }
        Spawnable car = {.number = i};
        TextWriter label(car.label);
        writeNameOf(label, model);
        spawnable.add(car);
    }
    for (const Spawnable &car : spawnable) {
        spawnRows.add(spawnRow(car));
    }
    if (spawnRows.isEmpty()) {
        spawnRows.add(Info("No cars found", nullptr).about("Send the three .pft files of a car into the folder first"));
    }
    spawnOwnPage.items = spawnRows;
}

/* --- Saving the game's own -------------------------------------------------------------------- */

void openCarsToSave(const Page &page);

Page savePage = {.title = "Save a car's files", .opened = openCarsToSave};

void saveCar(const CatalogEntry &entry) {
    const VehicleInfo *const info = infoOf(vehicleOf(entry));
    if (isSavingStockModel() || !info) {
        showHelp("One at a time. It is not done yet.");
        return;
    }
    saveStockModel(CustomModel::Kind::Car, info->modelName);
    showHelp("Saving it. It is in the list of your cars then.");
}

void openCarsToSave(const Page & /*page*/) {
    static Catalog cars;
    cars = {.groups = vehicleGroups(), .choose = saveCar};
    cars.open(savePage);
}

/* --- The page ----------------------------------------------------------------------------------- */

ModelRows cars(CustomModel::Kind::Car);
FixedList<Item, ModelRows::most + 16> rows;
int32_t resultRow;
int32_t savedRow;

void switchAllOff() {
    delivery.stop();
    switchCustomModelsOff();
    showHelp("All of your cars and clothes are switched off.");
}

void writeRows() {
    rows.clear();
    rows.add(Section("My cars"));
    if (!canHaveModels()) {
        rows.add(modelItems::notPossible);
    }
    cars.addTo(rows);
    if (cars.isEmpty()) {
        rows.add(Info("No cars yet", nullptr).about("Put the three .pft files of a car into the folder below"));
    }
    rows.add(Section("Use them"));
    rows.add(Submenu("Spawn your cars", spawnOwnPage)
                 .icon(icons::carSport)
                 .about("Pick one: it is switched on and put in front of you"));
    rows.add(Action("Switch all off", switchAllOff).about("Your clothes too. Each goes once nobody uses it any more"));
    rows.add(Section("The game's own cars"));
    rows.add(Action("Test custom cars", [] { delivery.startTest(); })
                 .icon(icons::check)
                 .about("Saves the game's own Cypher, puts it back in from the file and spawns it"));
    rows.add(Submenu("Save a car's files", savePage)
                 .about("To make your own from them, or to put them back in for a first test"));
    savedRow = rows.size();
    rows.add(modelItems::saved());
    rows.add(Section("More"));
    rows.add(modelItems::lookAgain());
    rows.add(modelItems::onlyCheck());
    resultRow = rows.size();
    rows.add(modelItems::result());
    rows.add(
        Info("Folder", nullptr).showing(ol::files::cars).about("Send cars there with FTP, each in its own folder"));
    customCarsPage.items = rows;
}

template <typename Rows> bool isShown(const Rows &list) {
    const Item *const selected = selectedItem();
    return selected && selected >= list.begin() && selected < list.end();
}

/* Nobody looks at the page for as long as that takes. */
void tellWhatWasSaved() {
    static bool wasSaving;
    const bool isSaving = isSavingStockModel();
    if (wasSaving && !isSaving) {
        showHelp(stockModelReport());
    }
    wasSaving = isSaving;
}

void frame() {
    if (!isTick(Delivery::checkedEvery)) {
        return;
    }
    tellWhatWasSaved();
    delivery.update();
    if (isShown(spawnRows) && spawnList != customModelList()) {
        openSpawn(spawnOwnPage);
    }
    if (!isShown(rows)) {
        return;
    }
    if (cars.isOld()) {
        writeRows();
        return;
    }
    cars.refresh(rows);
    rows[resultRow] = modelItems::result();
    rows[savedRow] = modelItems::saved();
}

} // namespace

Page customCarsPage = {
    .title = "Custom Cars",
    .opened =
        [](const Page & /*page*/) {
            writeRows();
            lookForCustomModels();
        },
};

const Feature customCarsFeature = {.init =
                                       [] {
                                           customCarsPage.items = {};
                                           delivery.stop();
                                       }, .frame = frame};
