#include "self/borrowed_clothes.hpp"

#include "common/fixed_list.hpp"
#include "common/real_time.hpp"
#include "self/dresser.hpp"
#include "self/wardrobe.hpp"

using namespace ol;

namespace borrowed {

namespace {

constexpr int32_t noPart = -1;

RealTime realTime;
float seconds; /* since the last change began */

float now() {
    return seconds;
}

int32_t partOf(ClothesSlot slot) {
    switch (slot) {
    case ClothesSlot::Hats:
    case ClothesSlot::Helmets:
    case ClothesSlot::Headbands:
        return static_cast<int32_t>(Part::Hat);
    case ClothesSlot::Glasses:
    case ClothesSlot::Sunglasses:
    case ClothesSlot::Goggles:
        return static_cast<int32_t>(Part::Eyes);
    case ClothesSlot::Masks:
    case ClothesSlot::FaceCloths:
        return static_cast<int32_t>(Part::Mask);
    case ClothesSlot::Headphones:
        return static_cast<int32_t>(Part::Headset);
    case ClothesSlot::BodyArmour:
    case ClothesSlot::Gilets:
        return static_cast<int32_t>(Part::Vest);
    case ClothesSlot::Gloves:
        return static_cast<int32_t>(Part::Gloves);
    default:
        return noPart;
    }
}

/* Nobody lends their jewellery. */
bool isJewellery(ClothesSlot slot) {
    switch (slot) {
    case ClothesSlot::Watches:
    case ClothesSlot::Bracelets:
    case ClothesSlot::LeftBracelets:
    case ClothesSlot::Rings:
    case ClothesSlot::Necklaces:
    case ClothesSlot::Earrings:
    case ClothesSlot::LobePiercings:
    case ClothesSlot::NosePiercings:
    case ClothesSlot::LipPiercings:
    case ClothesSlot::LeftEarPiercings:
    case ClothesSlot::RightEarPiercings:
    case ClothesSlot::LeftBrowPiercings:
    case ClothesSlot::RightBrowPiercings:
    case ClothesSlot::Grillz:
        return true;
    default:
        return false;
    }
}

class Change {
  public:
    void begin(uint64_t model, uint32_t without) {
        cancel();
        model_ = model;
        without_ = without;
        problem_ = nullptr;
        seconds = 0.0F;
        go(Step::Asking);
    }

    void update();

    void forget() {
        cancel();
        *this = {};
    }

    [[nodiscard]] bool isRunning() const { return step_ != Step::None; }
    [[nodiscard]] const char *problem() const { return problem_; }

    [[nodiscard]] bool has(Part part) const {
        for (const ClothesPiece &piece : pieces_) {
            if (partOf(piece.slot) == static_cast<int32_t>(part)) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool isOn(Part part) const { return has(part) && (without_ & bitOf(part)) == 0; }

    void set(Part part, bool on) {
        if (isRunning() || !has(part) || on == isOn(part)) {
            return;
        }
        without_ ^= bitOf(part);
        for (const ClothesPiece &piece : pieces_) {
            if (partOf(piece.slot) != static_cast<int32_t>(part)) {
                continue;
            }
            if (on) {
                dresser.putOn(piece);
            } else {
                dresser.takeOff(piece.slot);
            }
        }
        allowNewOutfit();
    }

    static Change &change();

  private:
    enum class Step : uint8_t { None, Asking, Loading, Looking, Dressing, OneByOne, Finishing };

    static uint32_t bitOf(Part part) { return 1U << static_cast<uint32_t>(part); }

    void go(Step step) {
        step_ = step;
        since_ = now();
    }

    void cancel() {
        if (lender_) {
            lender_.remove();
        }
        lender_ = {};
        step_ = Step::None;
    }

    void giveUp(const char *why) {
        cancel();
        pieces_.clear();
        problem_ = why;
    }

    void ask();
    void appeared(const Person &person);
    void look();
    void dress();
    void dressOneByOne();

    Step step_ = Step::None;
    float since_ = 0.0F;
    uint64_t model_ = 0;
    uint32_t without_ = 0;
    const char *problem_ = nullptr;
    Person lender_;
    FixedList<ClothesPiece, 32> pieces_; /* all of them, with the parts that stay off */
    FixedList<ClothesPiece, 32> worn_;   /* what the player puts on */
    FixedList<ClothesSlot, 32> bare_;    /* and takes off for it */
    int32_t next_ = 0;
    int32_t fitting_ = 0;
};

Change &Change::change() {
    static constinit Change only;
    return only;
}

void Change::ask() {
    constexpr float longest = 12.0F; /* seconds */
    constexpr float behind = 14.0F;  /* metres */
    const Player player = Player::current();
    const Vec3 forward = player.forward().horizontal();
    if (requestPerson({.model = model_, .position = player.position() - (forward * behind), .forward = forward},
                      [](const Person &person) { change().appeared(person); })) {
        if (step_ == Step::Asking) { /* or else they are there already */
            go(Step::Loading);
        }
    } else if (now() - since_ > longest) {
        giveUp("The game has nobody with this uniform right now");
    }
}

void Change::appeared(const Person &person) {
    if (step_ != Step::Loading && step_ != Step::Asking) {
        if (person) {
            person.remove();
        }
        return;
    }
    if (!person) {
        giveUp("This uniform did not load");
        return;
    }
    lender_ = person;
    natives::entityKeep.call(person, true, 0);
    person.setVisible(false);
    person.setFrozen(true);
    menu::natives::pedIgnoreEvents.call(person, true);
    go(Step::Looking);
}

void Change::look() {
    static ClothesPiece room[mostClothesOnPerson];
    constexpr float atFirst = 0.7F; /* seconds */
    constexpr float longest = 5.0F;
    constexpr int32_t least = 2; /* pieces */
    if (now() - since_ < atFirst) {
        return;
    }
    pieces_.clear();
    worn_.clear();
    bare_.clear();
    for (const ClothesPiece &piece : lender_.clothes().garments(room)) {
        if (isJewellery(piece.slot)) {
            continue;
        }
        pieces_.add(piece);
        const int32_t part = partOf(piece.slot);
        if (part == noPart || (without_ & (1U << static_cast<uint32_t>(part))) == 0) {
            worn_.add(piece);
        }
    }
    if (worn_.size() < least) {
        if (!lender_ || now() - since_ > longest) {
            giveUp("This uniform has nothing that you can wear");
        }
        return;
    }
    for (const ClothesPiece &piece : Player::current().clothes().garments(room)) {
        const bool isKept =
            isJewellery(piece.slot) || piece.slot == ClothesSlot::Socks || piece.slot == ClothesSlot::Glasses;
        if (!isKept) {
            bare_.add(piece.slot);
        }
    }
    lender_.remove();
    lender_ = {};
    go(Step::Dressing);
}

void Change::dress() {
    constexpr float longest = 8.0F; /* seconds */
    if (Clothes::isChanging()) {
        if (now() - since_ > longest) {
            giveUp("The game is still busy with your last clothes");
        }
        return;
    }
    if (Player::current().clothes().change(worn_, bare_)) {
        allowNewOutfit();
        go(Step::Finishing);
        return;
    }
    next_ = 0;
    fitting_ = 0;
    go(Step::OneByOne);
}

/* One of them may be nothing for the player, and the game refuses all of them then. */
void Change::dressOneByOne() {
    if (Clothes::isChanging()) {
        return;
    }
    if (next_ >= worn_.size()) {
        if (fitting_ > 0) {
            go(Step::Finishing);
        } else {
            giveUp("Nothing of this uniform fits you");
        }
        return;
    }
    if (Player::current().clothes().putOn(worn_[next_])) {
        allowNewOutfit();
        fitting_++;
    }
    next_++;
}

void Change::update() {
    constexpr float longest = 15.0F; /* seconds */
    const float passed = realTime.passed();
    if (!isRunning()) {
        return;
    }
    seconds += passed;
    if (!Player::current()) {
        cancel();
    }
    switch (step_) {
    case Step::None:
        break;
    case Step::Asking:
        ask();
        break;
    case Step::Loading:
        if (now() - since_ > longest) {
            giveUp("This uniform did not load");
        }
        break;
    case Step::Looking:
        look();
        break;
    case Step::Dressing:
        dress();
        break;
    case Step::OneByOne:
        dressOneByOne();
        break;
    case Step::Finishing:
        if (!Clothes::isChanging()) {
            step_ = Step::None;
        }
        break;
    }
}

} // namespace

bool wear(uint64_t model, uint32_t without) {
    if (!areKnown(ol::needs<needs>)) {
        return false;
    }
    Change::change().begin(model, without);
    return true;
}

bool isChanging() {
    return Change::change().isRunning();
}

const char *problem() {
    return Change::change().problem();
}

bool has(Part part) {
    return Change::change().has(part);
}

bool isOn(Part part) {
    return Change::change().isOn(part);
}

void set(Part part, bool on) {
    Change::change().set(part, on);
}

void forget() {
    Change::change().forget();
}

const Feature feature = {.init = forget, .frame = [] { Change::change().update(); }};

} // namespace borrowed
