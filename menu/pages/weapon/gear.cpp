#include "weapon/gear.hpp"

#include "weapon/carried.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace gear {

namespace {

class Belt {
  public:
    void fill(List<const Weapon> weapons) {
        *this = {};
        for (const Weapon weapon : weapons) {
            if (!wanted_.has(weapon)) {
                wanted_.add(weapon);
            }
        }
        begin();
    }

    void update() {
        constexpr uint32_t retryTicks = 12;
        constexpr uint32_t toArrive = 90;
        constexpr int32_t mostRefusals = 14;
        if (!isTaking()) {
            return;
        }
        if (!Player::current()) {
            *this = {};
            return;
        }
        const Weapon weapon = wanted_[next_];
        const uint32_t waited = tickNumber() - askedAt_;
        if (inventory().hasWeapon(weapon)) {
            fillAmmo(weapon);
            goOn();
        } else if (isAsked_ && waited > toArrive) {
            /* The game said yes, but it did not come. */
            refuse(weapon);
        } else if (!isAsked_ && waited >= retryTicks) {
            constexpr int32_t thrownAmount = 5;
            if (inventory().giveWeapon(weapon, roomOf(weapon) == Room::Thrown ? thrownAmount : 0)) {
                isAsked_ = true;
                askedAt_ = tickNumber();
            } else {
                refuse(weapon);
            }
        }
        if (isTaking() && refusals_ > mostRefusals) {
            goOn();
        }
    }

    [[nodiscard]] bool isTaking() const { return next_ < wanted_.size(); }

  private:
    static Inventory inventory() { return Player::current().inventory(); }

    /* A melee weapon needs its room before it is given. */
    void begin() {
        askedAt_ = tickNumber();
        isAsked_ = false;
        refusals_ = 0;
        if (isTaking() && roomOf(wanted_[next_]) == Room::Melee && !inventory().hasWeapon(wanted_[next_])) {
            makeRoom(wanted_[next_]);
        }
    }

    void goOn() {
        next_++;
        if (isTaking()) {
            begin();
        } else {
            emptyHands();
        }
    }

    void refuse(Weapon weapon) {
        constexpr int32_t withoutRoom = 5; /* there is nothing left to put away, so it will hardly work */
        refusals_ += makeRoom(weapon) ? 1 : withoutRoom;
        isAsked_ = false;
        askedAt_ = tickNumber();
    }

    /* What was only picked up goes first, and what is in the hands last. */
    [[nodiscard]] const CarriedWeapon *worst(const CarriedWeapons &carried, Room room) const {
        const Weapon held = inventory().currentWeapon();
        const CarriedWeapon *best = nullptr;
        for (const CarriedWeapon &one : carried) {
            if (roomOf(one.weapon) != room || wanted_.has(one.weapon)) {
                continue;
            }
            if (!best || (one.isOwned != best->isOwned ? best->isOwned : best->weapon == held)) {
                best = &one;
            }
        }
        return best;
    }

    bool makeRoom(Weapon weapon) const { // NOLINT(modernize-use-nodiscard)
        const Room room = roomOf(weapon);
        if (room < Room::Melee) {
            return false;
        }
        const CarriedWeapons carried = carriedWeapons();
        const CarriedWeapon *const one = worst(carried, room);
        return one && one->putAway();
    }

    FixedList<Weapon, 16> wanted_;
    int32_t next_ = 0;
    uint32_t askedAt_ = 0;
    int32_t refusals_ = 0;
    bool isAsked_ = false; /* the game took it, and it is on its way */
};

constinit Belt belt;

} // namespace

void take(List<const Weapon> weapons) {
    if (areKnown(needs<Inventory::weaponNeeds>)) {
        belt.fill(weapons);
    }
}

bool isTaking() {
    return belt.isTaking();
}

void stop() {
    belt = {};
}

bool putAway(Weapon weapon) {
    bool any = false;
    for (const CarriedWeapon &one : carriedWeapons()) {
        any = (one.weapon == weapon && one.putAway()) || any;
    }
    return any;
}

void emptyHands() {
    constexpr auto bareHands = static_cast<Weapon>(0xa2719263);
    const Player player = Player::current();
    if (player && !player.vehicle()) {
        player.inventory().equip(bareHands);
    }
}

const Feature feature = {.init = stop, .frame = [] { belt.update(); }};

} // namespace gear
