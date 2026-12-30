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

    /* Nobody when there are none. */
    [[nodiscard]] ol::Person nearestTo(const ol::Person &person, const ol::Person &butNot = {}) const;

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
