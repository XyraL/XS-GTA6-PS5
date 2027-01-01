#pragma once

#include "ol/ol.hpp"

#include "common/fixed_list.hpp"

/* Whom the guards attack without being told. */
enum class Targets : int32_t { Enemies, PoliceToo, Everybody, Nobody };
inline constexpr const char *targetNames[] = {"My enemies", "The police too", "Everybody near", "Nobody", nullptr};

/* Those near the player who should be attacked. Whoever attacks the player or a guard is always one of them. */
class Foes {
  public:
    static constexpr int32_t most = 24;

    /* Looks around again. Nobody who is among the guards becomes a foe. */
    void update(Targets targets, ol::List<const ol::Person> guards);

    void forgetAll() { foes_.clear(); }

    [[nodiscard]] bool isEmpty() const { return foes_.isEmpty(); }
    [[nodiscard]] bool has(const ol::Person &person) const;

    /* The one nearest to the player, or nobody when there are none. */
    [[nodiscard]] ol::Person nearest() const;

    /* Whom a guard should fight: first whoever is near the player, then whoever is near the guard, and not all of them
     * the same one. They stay with the one they have, unless another is much closer. */
    [[nodiscard]] ol::Person choose(const ol::Person &guard, const ol::Person &last, const ol::Person &butNot,
                                    int32_t (*countOthers)(const ol::Person &foe, const ol::Person &guard)) const;

    /* Whether somebody fights any of them right now. */
    [[nodiscard]] bool areFoughtBy(const ol::Person &person) const;

  private:
    struct Foe {
        ol::Person person;
        bool isAttacker = false;
        uint32_t attackedAt = 0;
        float distance = 0.0F; /* from the player */

        [[nodiscard]] bool isBefore(const Foe &other) const;
    };

    class Search;

    FixedList<Foe, most> foes_; /* the attackers first, and then the nearest */
};
