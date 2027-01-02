#pragma once

#include "ol/ol.hpp"

#include "bodyguard/formation.hpp"
#include "common/fixed_list.hpp"

/* Notices guards whom the game has turned against the player, as a shot nearby or a crime can do, and takes them
 * back. */
class Loyalty {
  public:
    /* Call it in every frame, because a shot lasts only one. */
    void watch(ol::List<const ol::Person> guards);

    [[nodiscard]] bool isAfterPlayer(const ol::Person &guard) const;

    /* The player or the other guard whom they fight, or nobody. */
    [[nodiscard]] ol::Person opponentOf(const ol::Person &guard, ol::List<const ol::Person> guards) const;

    /* Whether they were taken back just now. It takes the game a moment to end a fight. */
    [[nodiscard]] bool isSettling(const ol::Person &guard) const;

    /* Takes them back. Returns false when it did not help often enough: then they have to go. */
    bool settle(const ol::Person &guard, const ol::Person &opponent, bool keepsTask);

    void forgetAll() { records_.clear(); }

  private:
    struct Record {
        ol::Person guard;
        int32_t shots = 0; /* at the player, without one at anybody else */
        int32_t turns = 0; /* not long after each other */
        uint32_t turnedAt = 0;
        uint32_t settledAt = 0;
    };

    [[nodiscard]] const Record *find(const ol::Person &guard) const;
    Record &recordOf(const ol::Person &guard);

    FixedList<Record, FormationOrders::most> records_;
};
