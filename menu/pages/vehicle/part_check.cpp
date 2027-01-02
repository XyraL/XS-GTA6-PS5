#include "vehicle/part_check.hpp"

using namespace ol;

namespace {

/* A vehicle looks broken without these. */
constexpr PartSlot bodySlots[] = {
    PartSlot::Rims,       PartSlot::Tyres,       PartSlot::TyreShape,     PartSlot::BrakeDiscs,   PartSlot::Calipers,
    PartSlot::BodyKit,    PartSlot::FrontBumper, PartSlot::RearBumper,    PartSlot::Bonnet,       PartSlot::Boot,
    PartSlot::Doors,      PartSlot::FrontDoors,  PartSlot::Wings,         PartSlot::Mirrors,      PartSlot::Roof,
    PartSlot::Windows,    PartSlot::Headlights,  PartSlot::Grill,         PartSlot::Truckbed,     PartSlot::FuelTank,
    PartSlot::Handlebars, PartSlot::Forks,       PartSlot::FrontMudguard, PartSlot::RearMudguard,
};

/* Without the second of these, the first is used for both axles. */
struct Axles {
    PartSlot both;
    PartSlot one;
};

constexpr Axles axleSlots[] = {
    {.both = PartSlot::Rims, .one = PartSlot::RearRims},
    {.both = PartSlot::TyreShape, .one = PartSlot::RearTyreShape},
    {.both = PartSlot::BrakeDiscs, .one = PartSlot::RearBrakeDiscs},
    {.both = PartSlot::Calipers, .one = PartSlot::FrontCalipers},
    {.both = PartSlot::Calipers, .one = PartSlot::RearCalipers},
};

bool isBody(PartSlot slot) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const PartSlot each : bodySlots) {
        if (each == slot) {
            return true;
        }
    }
    return false;
}

/* A list of parts with its own room. */
class PartList {
  public:
    [[nodiscard]] List<const VehiclePart> all() const { return {parts_, used_}; }

    void clear() { used_ = 0; }

    void readFrom(const Vehicle &vehicle) { used_ = vehicle.parts(parts_).size(); }

    void add(const VehiclePart &part) {
        if (part && used_ < count(parts_)) {
            parts_[used_++] = part;
        }
    }

    /* In place of the one in the same slot. */
    void set(const VehiclePart &part) {
        for (VehiclePart &each : List<VehiclePart>(parts_, used_)) {
            if (each.slot == part.slot) {
                each = part;
                return;
            }
        }
        add(part);
    }

    [[nodiscard]] bool has(const VehiclePart &part) const {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const VehiclePart &each : all()) {
            if (each == part) {
                return true;
            }
        }
        return false;
    }

    /* The first one, or an empty part. */
    [[nodiscard]] VehiclePart in(PartSlot slot) const {
        for (const VehiclePart &each : all()) {
            if (each.slot == slot) {
                return each;
            }
        }
        return {};
    }

  private:
    VehiclePart parts_[mostWornParts];
    int32_t used_ = 0;
};

/* What the vehicle wore before its first ready-made look, and what the last look was. */
Vehicle dressed;
PartList original;
PartList lastLook;

PartList worn;   /* right now, only for a moment */
PartList wanted; /* the same */

/* A part that should be there soon. */
struct Wish {
    VehiclePart part;
    VehiclePart old; /* what was in its slot before, or an empty part */
    bool wasThere = false;
};

class Wishes {
  public:
    /* The ones for another vehicle are forgotten. */
    void startFor(const Vehicle &vehicle) {
        if (vehicle_ != vehicle) {
            vehicle_ = vehicle;
            used_ = 0;
        }
        changedAt_ = tickNumber();
        round_ = 0;
    }

    void clear() { used_ = 0; }

    void add(const VehiclePart &part, const VehiclePart &old) {
        for (Wish &wish : all()) {
            if (wish.part.slot == part.slot) {
                wish.part = part; /* the old one is still the last that was really there */
                wish.wasThere = false;
                return;
            }
        }
        if (used_ < count(wishes_)) {
            wishes_[used_++] = {.part = part, .old = old};
        }
    }

    void forget(PartSlot slot) {
        for (int32_t i = 0; i < used_; i++) {
            if (wishes_[i].part.slot == slot) {
                wishes_[i] = wishes_[--used_];
                return;
            }
        }
    }

    /* After every change: many parts are there at once. */
    void look() {
        worn.readFrom(vehicle_);
        for (Wish &wish : all()) {
            wish.wasThere = wish.wasThere || worn.has(wish.part);
        }
    }

    void update() {
        constexpr uint32_t rounds[] = {10, 30, 75, 150, 180}; /* frames after the last change */
        constexpr int32_t lastTry = 3;
        if (used_ == 0 || tickNumber() - changedAt_ < rounds[round_]) {
            return;
        }
        if (!vehicle_) {
            used_ = 0;
            return;
        }
        look();
        if (round_ < lastTry) {
            tryAgain();
        } else if (round_ == lastTry) {
            giveOldBack();
        } else {
            report();
            used_ = 0;
        }
        round_++;
    }

  private:
    [[nodiscard]] List<Wish> all() { return {wishes_, used_}; }

    /* Something else may have taken a part off for a good reason, such as the player or a part that does not go with
     * it. Only the body must not have holes. */
    [[nodiscard]] static bool isMissing(const Wish &wish) {
        if (worn.has(wish.part)) {
            return false;
        }
        const VehiclePart now = worn.in(wish.part.slot);
        return wish.wasThere ? isBody(wish.part.slot) && !now : !now || now == wish.old;
    }

    void tryAgain() {
        for (const Wish &wish : all()) {
            if (isMissing(wish)) {
                write("put on again", wish.part);
                vehicle_.fit(wish.part);
            }
        }
    }

    void giveOldBack() {
        int32_t given = 0;
        for (const Wish &wish : all()) {
            if (isMissing(wish) && !worn.in(wish.part.slot)) {
                write("the game does not take", wish.part);
                if (wish.old && wish.old != wish.part) {
                    write("so this is back", wish.old);
                    vehicle_.fit(wish.old);
                    given++;
                }
            }
        }
        if (given > 0) {
            showHelp("The game did not take every part, so the old ones are back on.");
        }
    }

    void report() {
        int32_t missing = 0;
        for (const Wish &wish : all()) {
            missing += worn.has(wish.part) ? 0 : 1;
        }
        char line[192];
        log(TextWriter(line)
                .append("parts: ", used_ - missing, " of ", used_, " are on, rims ", Hex{worn.in(PartSlot::Rims).id},
                        " size ", Hex{worn.in(PartSlot::RimSize).id}, " tyres ", Hex{worn.in(PartSlot::Tyres).id},
                        " shape ", Hex{worn.in(PartSlot::TyreShape).id})
                .text());
    }

    static void write(const char *what, const VehiclePart &part) {
        char line[96];
        log(TextWriter(line)
                .append("parts: ", what, " ", Hex{part.id}, " in slot ", Hex{static_cast<uint32_t>(part.slot)})
                .text());
    }

    Vehicle vehicle_;
    Wish wishes_[mostWornParts];
    int32_t used_ = 0;
    uint32_t changedAt_ = 0;
    int32_t round_ = 0;
};

Wishes wishes;

void wearWanted(const Vehicle &vehicle) {
    wishes.startFor(vehicle);
    wishes.clear();
    for (const VehiclePart &part : wanted.all()) {
        const VehiclePart now = worn.in(part.slot);
        wishes.add(part, (now || dressed != vehicle) ? now : original.in(part.slot));
    }
    vehicle.wear(wanted.all());
    wishes.look();
}

/* Whether a look that has nothing for this slot leaves what the vehicle had there. */
bool staysOn(PartSlot slot, bool (*comesOff)(PartSlot slot)) {
    for (const Axles &axles : axleSlots) {
        if (axles.one == slot) {
            return !wanted.in(axles.both);
        }
    }
    return isBody(slot) || slot == PartSlot::RimSize || !comesOff(slot);
}

} // namespace

namespace part_check {

void fit(const Vehicle &vehicle, const VehiclePart &part) {
    const VehiclePart old = vehicle.partIn(part.slot);
    if (!part || old == part) {
        return;
    }
    wishes.startFor(vehicle);
    wishes.add(part, old);
    vehicle.fit(part);
    wishes.look();
}

void takeOff(const Vehicle &vehicle, PartSlot slot) {
    wishes.forget(slot);
    vehicle.takeOff(slot);
}

void wear(const Vehicle &vehicle, List<const VehiclePart> parts) {
    worn.readFrom(vehicle);
    wanted.clear();
    for (const VehiclePart &part : parts) {
        wanted.add(part);
    }
    wearWanted(vehicle);
}

void wearLook(const Vehicle &vehicle, List<const VehiclePart> look, bool (*comesOff)(PartSlot slot)) {
    worn.readFrom(vehicle);
    if (dressed != vehicle) {
        dressed = vehicle;
        original = worn;
        lastLook.clear();
    }
    wanted.clear();
    for (const VehiclePart &part : look) {
        wanted.set(part);
    }
    static PartList kept;
    kept.clear();
    for (const VehiclePart &part : original.all()) {
        if (!wanted.in(part.slot) && staysOn(part.slot, comesOff)) {
            kept.add(part);
        }
    }
    for (const VehiclePart &part : worn.all()) {
        const bool isFromLastLook = lastLook.has(part) && !original.has(part);
        if (!wanted.in(part.slot) && !kept.in(part.slot) && !isFromLastLook && !comesOff(part.slot)) {
            kept.add(part);
        }
    }
    lastLook = wanted;
    for (const VehiclePart &part : kept.all()) {
        wanted.add(part);
    }
    wearWanted(vehicle);
}

} // namespace part_check

const Feature partCheckFeature = {.frame = [] { wishes.update(); }};
