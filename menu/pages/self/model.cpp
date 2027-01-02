#include "self/model.hpp"

#include "common/people.hpp"
#include "self/body_shape.hpp"
#include "self/body_sliders.hpp"
#include "self/custom_clothes.hpp"
#include "self/outfits.hpp"
#include "self/self.hpp"
#include "self/wardrobe.hpp"
#include "weapon/carried.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace {

/* A model is worn like clothes, and moves with the bones of the player. Those of an animal or of the other sex do not
 * fit: hair floats beside the head, and eyes and teeth stick out. So the player gets that whole body instead: see
 * playAsWhole. */
constexpr int32_t modelGroups = peopleGroup::firstAnimals;

/* Whose body the player has as somebody else. Missions do not start for the body of another one. */
enum class BodyChoice : uint8_t { Fitting, Theirs, Mine };
constexpr const char *bodyChoiceNames[] = {"The one that fits", "Always theirs", "Always mine", nullptr};
int32_t bodyChoice;

bool keepWeapons;
bool keepAfterDeath;
bool keepForGood;

/* The settings keep a model as the two halves of its hash. */
uint64_t modelAt(List<const uint32_t> numbers, int32_t place) {
    return (static_cast<uint64_t>(numbers[place * 2]) << 32U) | numbers[(place * 2) + 1];
}

void putModel(List<uint32_t> numbers, int32_t place, uint64_t model) {
    numbers[place * 2] = static_cast<uint32_t>(model >> 32U);
    numbers[(place * 2) + 1] = static_cast<uint32_t>(model);
}

/* --- Weapons --------------------------------------------------------------------------------- */

/* Gives back what a new body does not have any more. */
class WeaponKeeper {
  public:
    void remember() {
        weapons_ = playerLoadout();
        changedAt_ = tickNumber();
    }

    void update() {
        constexpr uint32_t settleFrames = 60;
        if (weapons_.isEmpty() || tickNumber() - changedAt_ < settleFrames) {
            return;
        }
        giveMissingWeapons(weapons_);
        weapons_.clear();
    }

    void forget() { weapons_.clear(); }

  private:
    Loadout weapons_;
    uint32_t changedAt_ = 0;
};

WeaponKeeper weaponKeeper;

/* --- Changes --------------------------------------------------------------------------------- */

Outfit loading; /* empty when nothing loads */
Person wearer;  /* whom it is for */
uint32_t loadStart;
uint64_t ownModel; /* before the first change */

struct Look {
    uint64_t model = 0;
    uint32_t variant = 0;
};

Look wanted; /* what loads */
Look worn;   /* the last change, for wearing it again after a death */

/* Who each character plays as for good, or 0 as themselves. */
namespace chosen {

uint32_t models[characterCount * 2];
uint32_t variants[characterCount];

void put(int32_t character, const Look &look) {
    if (character != noCharacter) {
        const List<uint32_t> all = variants;
        putModel(models, character, look.model);
        all[character] = look.variant;
    }
}

Look at(int32_t character) {
    const List<const uint32_t> all = variants;
    return character == noCharacter ? Look() : Look{.model = modelAt(models, character), .variant = all[character]};
}

void clear() {
    for (int32_t character = 0; character < characterCount; character++) {
        put(character, {});
    }
}

} // namespace chosen

uint32_t changedAt; /* the last change by this page, or 0 */

/* Whether the player's own clothes go on again once their own body is back. */
bool isReturning;
Task dressing;

/* The game draws a new body some frames after it is put on, and what nobody holds may be gone by then: legs, arms or
 * the head stay away. So the last two bodies stay loaded, the one that is worn and the one that may still show. */
class HeldBodies {
  public:
    void hold(const Outfit &outfit) {
        if (before_) {
            before_.release();
        }
        before_ = now_;
        now_ = outfit;
    }

    [[nodiscard]] const Outfit &now() const { return now_; }

    void forget() { *this = {}; }

  private:
    Outfit now_;
    Outfit before_;
};

HeldBodies held;
Task secondTime;
bool hasShown; /* the game said that the player has the new model */

bool hasNewModel(const Player &player) {
    return worn.model != 0 && player.model() == worn.model;
}

/* Everything is there now, so this fills in what was missing. Not when the game gave the player somebody else's body
 * in the meantime. */
void wearAgain() {
    const Player player = Player::current();
    const bool isSameBody = !hasShown || hasNewModel(player);
    if (held.now() && !loading && isSameBody && player.isAlive() && !isInAnotherBody() && !Clothes::isChanging()) {
        player.wear(held.now());
    }
}

Task report;

/* For the log, to see afterwards which body lost something. */
void logBody() {
    static ClothesPiece room[mostClothesOnPerson];
    if (!areKnown(needs<Clothes::needs>)) {
        return;
    }
    char line[96];
    TextWriter(line)
        .append("model: ")
        .append(Hex{held.now().id})
        .append(" wears ")
        .append(Player::current().clothes().pieces(room).size())
        .append(" pieces");
    log(line);
}

/* The game goes on calling the player by their own model in most other bodies. */
uint64_t visibleModel() {
    const uint64_t model = Player::current().model();
    return worn.model != 0 && model == ownModel && !isPlayingAsWhole() ? worn.model : model;
}

/* Of the character from the story, whoever they look like. */
uint64_t characterModel() {
    const uint64_t model = ownBody().model();
    return worn.model != 0 && model == worn.model ? ownModel : model;
}

bool isWearingAnother() {
    return worn.model != 0 && worn.model != ownModel;
}

/* Not as an animal. */
bool isPlayingAsPerson() {
    return isPlayingAsWhole() && !Player::current().isAnimal();
}

/* Whoever is in neither of the two known bodies is the other character, in their own. */
void noticeCharacter() {
    const uint64_t model = Player::current().model();
    if (worn.model == 0 || (model != ownModel && model != worn.model)) {
        ownModel = model;
        worn = {};
    }
}

/* Returns false when it cannot start now. */
bool wear(uint64_t model, uint32_t variant) {
    if (isPlayingAsWhole() && !isPlayingAsPerson()) {
        showHelp("You are an animal. Choose \"Back to my character\" first.");
        return false;
    }
    if (loading || isBodyLoading()) {
        showHelp("Wait for the last one to load.");
        return false;
    }
    wanted = {.model = model, .variant = variant};
    wearer = Player::current();
    isReturning = false;
    if (!isPlayingAsWhole()) {
        noticeCharacter();
    }
    loading = Outfit::startLoading(model, variant);
    loadStart = tickNumber();
    if (!loading) {
        showHelp("The game does not have this one.");
        return false;
    }
    return true;
}

void wearOnOwnBody() {
    if (wanted.model != visibleModel() && visibleModel() == ownModel) {
        rememberClothes();
    }
    wearer.wear(loading);
    worn = isReturning ? Look() : wanted;
    changedAt = tickNumber();
    hasShown = false;
    secondTime.cancel();
    secondTime = Scheduler::later({.frames = 20}, wearAgain);
    report.cancel();
    report = Scheduler::later({.frames = 150}, logBody);
    dressing.cancel();
    if (isReturning) {
        chosen::put(characterOf(ownModel), {});
        dressing = Scheduler::later({.frames = 45}, wearRememberedClothes);
    }
}

void stopLoading(const char *reason) {
    showHelp(reason);
    loading.release();
    loading = {};
}

void wearLoaded() {
    constexpr uint32_t mostLoadFrames = 300;
    if (!loading) {
        return;
    }
    if (Player::current() != wearer) {
        stopLoading("You are somebody else now. Choose again.");
    } else if (loading.isLoaded()) {
        if (Clothes::isChanging()) {
            return; /* those clothes are for the body from before, and would end up on the new one */
        }
        if (keepWeapons) {
            weaponKeeper.remember();
        }
        if (isPlayingAsWhole()) {
            wearer.wear(loading); /* what the own body wears stays as it is */
        } else {
            wearOnOwnBody();
        }
        allowNewOutfit();
        held.hold(loading);
        loading = {};
    } else if (tickNumber() - loadStart >= mostLoadFrames) {
        stopLoading("It did not load. Try again.");
    }
}

/* The list does not say the sex of most of the story. They share the body of Jason or Lucia, or have their own. */
bool needsWholeBody(uint64_t model) {
    const uint64_t own = characterModel();
    const auto choice = static_cast<BodyChoice>(bodyChoice);
    if (model == own || choice == BodyChoice::Mine || !areKnown(playAsWholeNeeds)) {
        return false;
    }
    const Sex sex = sexOf(model);
    const bool fits = sex != Sex::Unknown ? sex == sexOf(own) : haveSameBody(model, own);
    return choice == BodyChoice::Theirs || !fits;
}

Task afterReturn; /* what waits until the player is in their own body */
constexpr uint32_t returnFrames = 31;

void becomeWhole(uint64_t model, void (*before)() = nullptr) {
    if (loading || dressing || isBodyLoading()) {
        showHelp("Wait for the last one to load.");
    } else if (playAsWhole(model, before)) {
        afterReturn.cancel();
    }
}

/* The same as wear(), but in the right kind of body. */
void playAs(uint64_t model, uint32_t variant) {
    static Look next;
    const bool isAnimal = isPlayingAsWhole() && !isPlayingAsPerson();
    if (!isAnimal && needsWholeBody(model)) {
        becomeWhole(model, [] {
            if (keepWeapons) {
                weaponKeeper.remember();
            }
        });
        return;
    }
    afterReturn.cancel();
    if (!isPlayingAsPerson()) {
        wear(model, variant);
    } else if (const char *const reason = reasonToStay()) {
        showHelp(reason);
    } else if (loading || isBodyLoading()) {
        showHelp("Wait for the last one to load.");
    } else if (returnToOwnBody()) {
        next = {.model = model, .variant = variant};
        afterReturn = Scheduler::later({.frames = returnFrames}, [] { wear(next.model, next.variant); });
    }
}

void restore() {
    noticeCharacter();
    if (worn.model == 0) {
        chosen::put(playerCharacter(), {});
        showHelp("You are your own character.");
    } else if (wear(ownModel, 0)) {
        isReturning = worn.model != ownModel;
    }
}

extern bool isOwnBodyNew; /* the game made it, and nobody changed it since */

/* From another body, or from another model. */
void bringBack() {
    afterReturn.cancel();
    if (!isInAnotherBody()) {
        restore();
        return;
    }
    const int32_t character = characterOf(characterModel());
    if (!returnToOwnBody()) {
        return;
    }
    chosen::put(character, {});
    if (isWearingAnother() && !isOwnBodyNew) {
        afterReturn = Scheduler::later({.frames = returnFrames}, restore);
    }
}

bool hasDied;    /* until returnAfterDeath() has put the right body on */
uint64_t diedAs; /* the model of the made person that they were, or 0 */

/* The game may have left the player in the made body, or not. */
void returnFromMadeBody(uint64_t model) {
    const bool keeps = keepAfterDeath || keepForGood;
    if (isPlayingAsPerson() && !keeps) {
        bringBack();
    } else if (!isInAnotherBody() && keeps && !keepForGood) { /* for good, the ModelKeeper does it */
        playAs(model, 0);
    } else if (!isInAnotherBody() && !keeps && isWearingAnother()) {
        restore();
    }
}

/* The player is alive again, and died as somebody else. */
void returnFrom(uint64_t madeAs) {
    const bool keeps = keepAfterDeath || keepForGood;
    if (madeAs != 0) {
        returnFromMadeBody(madeAs);
    } else if (isInAnotherBody()) {
        return; /* what the own body wears can wait */
    } else if (!keeps && isWearingAnother()) {
        restore();
    } else if (keeps && Player::current().model() != worn.model) {
        wear(worn.model, worn.variant);
    }
}

/* The game leaves the player in the other body, but may change how it looks. */
void returnAfterDeath() {
    constexpr uint32_t settleFrames = 120;
    static uint32_t backAt;
    const Player player = Player::current();
    if (!player || (worn.model == 0 && diedAs == 0 && !isPlayingAsPerson())) {
        hasDied = false;
        diedAs = 0;
        return;
    }
    if (!player.isAlive()) {
        if (!hasDied) {
            diedAs = isPlayingAsPerson() ? player.model() : 0;
        }
        hasDied = true;
        backAt = tickNumber();
    } else if (hasDied && tickNumber() - backAt > settleFrames && !loading && !isBodyLoading()) {
        if (diedAs != 0 && reasonToStay()) {
            return;
        }
        const uint64_t before = diedAs;
        hasDied = false;
        diedAs = 0;
        returnFrom(before);
    }
}

/* Puts the chosen model on again when the game makes the player anew, such as for a save or the other character. */
class ModelKeeper {
  public:
    void update() {
        const Player player = Player::current();
        noticeBody(player);
        if (!keepForGood) {
            chosen::clear();
            isWaiting_ = false;
            return;
        }
        if (isInAnotherBody()) {
            if (isPlayingAsPerson()) {
                chosen::put(characterOf(characterModel()), {.model = player.model()});
            }
        } else if (worn.model != 0 && !isOwnBodyNew) {
            chosen::put(characterOf(ownModel), worn.model == ownModel ? Look() : worn);
        }
        if (!isWaiting_) {
            return;
        }
        if (loading || isBodyLoading() || !player || !player.isAlive() || player.vehicle()) {
            waitStart_ = tickNumber();
        } else if (tickNumber() - waitStart_ > settleFrames) {
            isWaiting_ = false;
            wearChosen();
        }
    }

    void reset() { *this = {}; }

  private:
    static constexpr uint32_t settleFrames = 300;

    struct Body {
        Handle handle;
        uintptr_t object = 0;

        friend bool operator==(const Body &a, const Body &b) = default;
    };

    /* A change by this page may give the player a new body as well, which has the right model already.
     * And somebody whom they took over keeps their looks. */
    void noticeBody(const Player &player) {
        constexpr uint32_t ownChangeFrames = 120;
        const Body now = {.handle = player.handle(), .object = player.object()};
        const bool isOwnChange = changedAt != 0 && tickNumber() - changedAt < ownChangeFrames;
        if (isInAnotherBody()) {
            waitStart_ = tickNumber();
            return; /* their own body is still the same one when they come back */
        }
        if (isOwnChange) {
            isOwnBodyNew = false;
            isWaiting_ = false;
        } else if (now != body_) {
            isOwnBodyNew = true;
            isWaiting_ = true;
            waitStart_ = tickNumber();
        }
        body_ = now;
    }

    static void wearChosen() {
        const Look look = chosen::at(playerCharacter());
        if (look.model != 0) {
            worn = {};
            playAs(look.model, look.variant);
        }
    }

    Body body_;
    bool isWaiting_ = false;
    uint32_t waitStart_ = 0;
};

ModelKeeper modelKeeper;
bool isOwnBodyNew;

void frame() {
    hasShown = hasShown || hasNewModel(Player::current());
    wearLoaded();
    weaponKeeper.update();
    returnAfterDeath();
    modelKeeper.update();
}

void reset() {
    loading = {};
    ownModel = 0;
    worn = {};
    changedAt = 0;
    held.forget();
    weaponKeeper.forget();
    modelKeeper.reset();
    isOwnBodyNew = false;
    hasDied = false;
    diedAs = 0;
    afterReturn = {};
}

void chooseRandom() {
    playAs(randomModel(peopleGroups[randomBelow(modelGroups)]), 0);
}

/* --- Model Changer --------------------------------------------------------------------------- */

void choose(const CatalogEntry &entry) {
    if (isAnimalModel(entry.id)) {
        becomeWhole(entry.id);
    } else {
        playAs(entry.id, 0);
    }
}

void goBack() {
    const char *const reason = isPlayingAsWhole() ? reasonToStay() : nullptr;
    if (reason) {
        showHelp(reason);
    } else {
        bringBack();
    }
}

extern Page modelsPage;

void openModels(const Page & /*page*/) {
    static Catalog models;
    models = {
        .groups = {peopleGroups.begin(), areKnown(playAsWholeNeeds) ? peopleGroups.size() : modelGroups},
        .choose = choose,
        .gameNameOf = guideNameOf,
    };
    models.open(modelsPage);
}

Page modelsPage = {.title = "Model Changer", .opened = openModels, .keepsRows = true};

/* --- Favourites ------------------------------------------------------------------------------ */

/* Models in the settings. The free places are at the end. */
namespace favourites {

constexpr int32_t most = 24;

uint32_t numbers[most * 2];

uint64_t at(int32_t place) {
    return modelAt(numbers, place);
}

void put(int32_t place, uint64_t model) {
    putModel(numbers, place, model);
}

int32_t size() {
    int32_t used = 0;
    while (used < most && at(used) != 0) {
        used++;
    }
    return used;
}

/* The place of a model, or the size when it is not there. */
int32_t find(uint64_t model) {
    int32_t place = 0;
    while (place < size() && at(place) != model) {
        place++;
    }
    return place;
}

/* Returns false when it is full. */
bool add(uint64_t model) {
    const int32_t place = size();
    if (place == most) {
        return false;
    }
    put(place, model);
    return true;
}

void remove(int32_t place) {
    const int32_t last = size() - 1;
    for (int32_t i = place; i < last; i++) {
        put(i, at(i + 1));
    }
    put(last, 0);
}

} // namespace favourites

const char *nameOfModel(uint64_t model) {
    for (const CatalogGroup &group : peopleGroups) {
        for (const CatalogEntry &entry : group.entries) {
            if (entry.id == model) {
                return entry.name;
            }
        }
    }
    return "Without a name";
}

void changeFavourite() {
    const uint64_t model = visibleModel();
    const int32_t place = favourites::find(model);
    if (place < favourites::size()) {
        favourites::remove(place);
        showHelp("It is not a favourite any more.");
    } else {
        showHelp(favourites::add(model) ? "It is a favourite now." : "There is no room for more favourites.");
    }
}

extern Page favouritesPage;

void openFavourites(const Page & /*page*/) {
    static CatalogEntry entries[favourites::most];
    static CatalogGroup group;
    static Catalog catalog;
    const int32_t size = favourites::size();
    for (int32_t i = 0; i < size; i++) {
        entries[i] = {.name = nameOfModel(favourites::at(i)), .id = favourites::at(i)};
    }
    group.entries = {entries, size};
    catalog = {
        .groups = {&group, 1},
        .choose = choose,
    };
    catalog.openGroup(favouritesPage, 0);
    if (size == 0) {
        showHelp("You have no favourite models yet.");
    }
}

Page favouritesPage = {.title = "Favourite models", .opened = openFavourites};

/* --- Game Ready Outfits ---------------------------------------------------------------------- */

extern Page outfitsPage;

uint64_t dressedModel;

/* The ones that the player's model has. */
void openOutfits(const Page & /*page*/) {
    static CatalogEntry variants[Catalog::mostEntries];
    static CatalogGroup group;
    static Catalog outfits;
    int32_t size = 0;
    dressedModel = visibleModel();
    for (const OutfitName &outfit : outfitNames) {
        if (size < count(variants) && Outfit::exists(dressedModel, outfit.variant)) {
            variants[size++] = {.name = outfit.name, .id = outfit.variant};
        }
    }
    group.entries = {variants, size};
    outfits = {
        .groups = {&group, 1},
        .choose = [](const CatalogEntry &entry) { wear(dressedModel, static_cast<uint32_t>(entry.id)); },
    };
    outfits.openGroup(outfitsPage, 0);
}

Page outfitsPage = {.title = "Game Ready Outfits", .opened = openOutfits};

/* --- The page -------------------------------------------------------------------------------- */

const Setting settings[] = {
    {"model_body", bodyChoice, bodyChoiceNames, 0},
    {"favourite_models", favourites::numbers},
    {"keep_weapons", keepWeapons, true},
    {"keep_model", keepAfterDeath, false},
    {"keep_model_for_good", keepForGood, false},
    {"chosen_models", chosen::models},
    {"chosen_variants", chosen::variants},
};

constexpr const OffsetId *modelNeeds = needs<outfitNeeds>;

constexpr Item items[] = {
    Submenu("Wardrobe Menu", wardrobePage).icon(icons::people),
    Submenu("Game Ready Outfits", outfitsPage)
        .needs(modelNeeds)
        .about("Complete outfits that the game has for your model"),
    Submenu("Custom Clothes", customClothesPage).about("Swap the prints of your clothes, or wear your own from files"),
    Action("Reset my outfit", [] { wear(visibleModel(), 0); })
        .needs(modelNeeds)
        .about("Puts on the first outfit of your model. Try this when a part of your body is missing"),
    Submenu("Body shape", bodyShapePage),
    Section("Character"),
    Submenu("Model Changer", modelsPage).needs(modelNeeds).about("Play as other people in the game, or as an animal"),
    Choice("Body of a new model", bodyChoice, bodyChoiceNames)
        .needs(needs<menu::natives::playerBecome, outfitNeeds, personNeeds>)
        .about("Hair may float on yours when it does not fit. Missions do not start in another body"),
    Submenu("Favourite models", favouritesPage).needs(modelNeeds),
    Action("Add or remove my model as favourite", changeFavourite),
    Action("Random model", chooseRandom).needs(modelNeeds),
    Action("Back to my character", goBack)
        .needs(modelNeeds)
        .about("Also gives back the clothes you wore before the change"),
    Toggle("Keep my weapons in a new body", keepWeapons)
        .needs(needs<carriedNeeds, Inventory::weaponNeeds>)
        .about("Gives back the weapons that a new model does not have"),
    Toggle("Keep my model after death", keepAfterDeath)
        .needs(needs<outfitNeeds, natives::entityHealth>)
        .about("When this is off, you are your own character again after you die"),
    Toggle("Always play as the model I choose", keepForGood)
        .needs(needs<outfitNeeds, natives::entityHealth, addresses::entityObject>)
        .about("You also get it back after loading a save; each character has their own"),
};

} // namespace

const Feature modelFeature = {.settings = settings, .init = reset, .frame = frame};

const Page modelPage = {.title = "Player Model Menu", .items = items};
