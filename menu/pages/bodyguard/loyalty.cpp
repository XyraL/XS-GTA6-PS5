#include "bodyguard/loyalty.hpp"

#include "common/fight.hpp"

using namespace ol;

const Loyalty::Record *Loyalty::find(const Person &guard) const {
    for (const Record &record : records_) {
        if (record.guard == guard) {
            return &record;
        }
    }
    return nullptr;
}

/* Makes one for somebody new, in place of the oldest when there are too many. */
Loyalty::Record &Loyalty::recordOf(const Person &guard) {
    for (Record &record : records_) {
        if (record.guard == guard) {
            return record;
        }
    }
    for (int32_t i = records_.size() - 1; i >= 0; i--) {
        if (!records_[i].guard) {
            records_.remove(i);
        }
    }
    if (records_.isFull()) {
        records_.remove(0);
    }
    records_.add({.guard = guard});
    return records_[records_.size() - 1];
}

/* Somebody who follows the player may have them as a target too, so only their shots count. */
void Loyalty::watch(List<const Person> guards) {
    if (!menu::natives::pedTarget.isKnown() || !menu::natives::pedShooting.isKnown()) {
        return;
    }
    for (const Person &guard : guards) {
        if ((menu::natives::pedShooting.call<uint32_t>(guard) & 1U) == 0) {
            continue;
        }
        const bool isAtPlayer = menu::natives::pedTarget.call<Handle>(guard) == Player::current().handle();
        Record &record = recordOf(guard);
        record.shots = isAtPlayer ? record.shots + 1 : 0;
    }
}

bool Loyalty::isAfterPlayer(const Person &guard) const {
    constexpr int32_t mostShots = 1; /* one may be a mistake */
    const Record *const record = find(guard);
    return isFighting(guard, Player::current()) || (record && record->shots > mostShots);
}

Person Loyalty::opponentOf(const Person &guard, List<const Person> guards) const {
    if (isAfterPlayer(guard)) {
        return Player::current();
    }
    for (const Person &other : guards) {
        if (other != guard && isFighting(guard, other)) {
            return other;
        }
    }
    return {};
}

bool Loyalty::isSettling(const Person &guard) const {
    constexpr uint32_t moment = 20; /* frames */
    const Record *const record = find(guard);
    return record && record->turns > 0 && tickNumber() - record->settledAt < moment;
}

bool Loyalty::settle(const Person &guard, const Person &opponent, bool keepsTask) {
    constexpr uint32_t moment = 90; /* frames: a fight that lasts counts again after that */
    constexpr uint32_t longAgo = 1800;
    constexpr int32_t mostTurns = 4;
    Record &record = recordOf(guard);
    const uint32_t age = tickNumber() - record.turnedAt;
    if (record.turns == 0 || age >= longAgo) {
        record.turns = 1;
        record.turnedAt = tickNumber();
    } else if (age >= moment) {
        record.turns++;
        record.turnedAt = tickNumber();
    }
    char text[160];
    log(TextWriter(text)
            .append("[guards] one turned on ", opponent == Player::current() ? "the player" : "another guard",
                    ", shots ", record.shots, ", times ", record.turns, ", group ",
                    Hex{static_cast<uint32_t>(groupOf(guard))}, ", player's ",
                    Hex{static_cast<uint32_t>(groupOf(Player::current()))})
            .text());
    record.shots = 0;
    record.settledAt = tickNumber();
    if (record.turns >= mostTurns) {
        return false;
    }
    winBack(guard, opponent, keepsTask);
    return true;
}
