#include "bodyguard/foes.hpp"

#include "common/fight.hpp"

using namespace ol;

namespace {

constexpr float farthestAttacker = 70.0F; /* metres; some have rifles */
constexpr float farthestOther = 40.0F;

/* The game does not always see an attacker as fighting: not while they run or look for the player. */
constexpr uint32_t attackerFrames = 240;

bool isWanted(const Person &person, Targets targets) {
    switch (targets) {
    case Targets::Enemies:
        return isEnemy(person);
    case Targets::PoliceToo:
        return isEnemy(person) || groupOf(person) == PersonGroup::Police;
    case Targets::Everybody:
        return person.isOut() && !person.isAnimal() && !isFriend(person);
    case Targets::Nobody:
        break;
    }
    return false;
}

bool attacksUs(const Person &person, List<const Person> guards) {
    if (isFighting(person, Player::current())) {
        return true;
    }
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Person &guard : guards) {
        if (isFighting(person, guard)) {
            return true;
        }
    }
    return false;
}

} // namespace

bool Foes::Foe::isBefore(const Foe &other) const {
    return isAttacker == other.isAttacker ? distance < other.distance : isAttacker;
}

/* Goes through the people near the player. */
class Foes::Search {
  public:
    static void run(Foes &foes, Targets targets, List<const Person> guards) {
        before_ = foes.foes_;
        found_.clear();
        guards_ = guards;
        targets_ = targets;
        eachNear(EntityKind::Person, farthestAttacker, consider);
        foes.foes_ = found_;
    }

  private:
    static bool isGuard(const Person &person) {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const Person &guard : guards_) {
            if (guard == person) {
                return true;
            }
        }
        return false;
    }

    static Foe knownAs(const Person &person) {
        for (const Foe &foe : before_) {
            if (foe.person == person) {
                return foe;
            }
        }
        return {.person = person};
    }

    static void consider(const Entity &entity) {
        const Person person = entity.asPerson();
        if (!person || !person.isAlive() || person == Player::current() || isGuard(person)) {
            return;
        }
        Foe foe = knownAs(person);
        foe.distance = person.distanceTo(Player::current());
        if (attacksUs(person, guards_) && !isFriend(person)) {
            foe.isAttacker = true;
            foe.attackedAt = tickNumber();
        } else if (foe.isAttacker) {
            foe.isAttacker = tickNumber() - foe.attackedAt < attackerFrames;
        }
        if (foe.isAttacker || (foe.distance < farthestOther && isWanted(person, targets_))) {
            add(foe);
        }
    }

    static void add(const Foe &foe) {
        int32_t place = found_.size();
        while (place > 0 && foe.isBefore(found_[place - 1])) {
            place--;
        }
        if (found_.isFull() && place < found_.size()) {
            found_.remove(found_.size() - 1);
        }
        found_.insert(place, foe);
    }

    static inline FixedList<Foe, most> before_;
    static inline FixedList<Foe, most> found_;
    static inline List<const Person> guards_;
    static inline Targets targets_ = Targets::Nobody;
};

void Foes::update(Targets targets, List<const Person> guards) {
    if (targets == Targets::Nobody) {
        foes_.clear();
    } else {
        Search::run(*this, targets, guards);
    }
}

bool Foes::has(const Person &person) const {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Foe &foe : foes_) {
        if (foe.person == person) {
            return true;
        }
    }
    return false;
}

Person Foes::nearest() const {
    const Foe *best = nullptr;
    for (const Foe &foe : foes_) {
        if (foe.person.isAlive() && (!best || foe.distance < best->distance)) {
            best = &foe;
        }
    }
    return best ? best->person : Person();
}

Person Foes::choose(const Person &guard, const Person &last, const Person &butNot,
                    int32_t (*countOthers)(const Person &foe, const Person &guard)) const {
    constexpr float ofGuard = 0.5F;
    constexpr float peaceful = 15.0F; /* metres, as if they were that much further away */
    constexpr float crowd = 8.0F;
    constexpr float change = 12.0F;
    Person chosen;
    float best = 0.0F;
    for (const Foe &foe : foes_) {
        if (foe.person == butNot || !foe.person.isAlive()) {
            continue;
        }
        const float far = foe.distance + (ofGuard * foe.person.distanceTo(guard)) +
                          (crowd * static_cast<float>(countOthers(foe.person, guard))) +
                          (foe.isAttacker ? 0.0F : peaceful) - (foe.person == last ? change : 0.0F);
        if (!chosen || far < best) {
            chosen = foe.person;
            best = far;
        }
    }
    return chosen;
}

bool Foes::areFoughtBy(const Person &person) const {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Foe &foe : foes_) {
        if (isFighting(person, foe.person)) {
            return true;
        }
    }
    return false;
}
