#pragma once

#include "bodyguard/formation.hpp"
#include "common/fixed_list.hpp"

/* Sees to it that those who should follow the player really do. The game takes the player's crew away while the police
 * are after them, lets go of whoever falls behind, and has no room for everybody. Whoever is left standing runs after
 * the player, and joins the crew again beside them. */
class Followers {
  public:
    static constexpr int32_t most = FormationOrders::most;

    /* Call it twice a second for everybody who has nothing else to do. */
    void lead(const ol::Person &person);

    void forget(const ol::Person &person);
    void forgetAll() { followers_.clear(); }

    static constexpr auto needs = ol::listOf<ol::Person::followNeeds, ol::Entity::moveNeeds, ol::natives::pedWalkTo>;

  private:
    struct Follower {
        ol::Person person;
        ol::Vec3 seenAt;
        ol::Vec3 goal;
        ol::Pace pace = ol::Pace::Walk;
        int32_t stood = 0; /* calls in a row without a step */
        int32_t lost = 0;  /* calls in a row too far away to come on foot */
        bool isRunning = false;
    };

    Follower *find(const ol::Person &person);
    static void look(Follower &follower);
    static void run(Follower &follower, const ol::Player &player);
    static void arrive(Follower &follower);
    static void bring(Follower &follower, const ol::Player &player);

    FixedList<Follower, most> followers_;
};
