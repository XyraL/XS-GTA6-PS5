#pragma once

#include "common/arming.hpp"
#include "online/axes.hpp"
#include "online/together.hpp"

/* Somebody in this game who does what another player does in theirs. */
namespace lan {

class Puppet {
  public:
    explicit operator bool() const { return static_cast<bool>(person_); }
    [[nodiscard]] const ol::Person &person() const { return person_; }

    /* Starts with somebody who was just made. */
    void start(const ol::Person &person);

    /* Takes them out of the world. */
    void remove();
    void forget() { *this = {}; }

    /* Call it in every frame, or less often when they are far away. */
    void update(const xl_player_state &state, const Role &role);

    /* A number of 0 for the file stops it. */
    void animate(const xl_animation &animation);

    /* How much of the full health this player has just taken from them, in percent. 0 for nothing. */
    int32_t takeDamage(const ol::Player &player);

  private:
    enum class Order : uint8_t { None, Walk, Aim };

    void live(const xl_player_state &state);
    void hold(ol::Weapon weapon);
    bool ride(const xl_player_state &state);
    void stepOut(const xl_player_state &state);
    void countShots(const xl_player_state &state);
    void moveOnFoot(const xl_player_state &state);
    void place(const xl_player_state &state);
    void face(float heading) const;
    void push(const ol::Vec3 &velocity, const ol::Vec3 &way);
    void walk(const xl_player_state &state);
    void stand(const xl_player_state &state);
    void aim(const xl_player_state &state);
    void shoot(const xl_player_state &state);
    void playAnimation(const xl_player_state &state);
    void followCuffs(bool isCuffed);
    bool holdHands(const xl_player_state &state, bool isUp);
    void stopOrders();

    ol::Person person_;
    Arming arming_;
    ol::Weapon weapon_ = ol::Weapon::None; /* that they should have in their hands */
    ol::Weapon wanted_ = ol::Weapon::None; /* on its way to them */
    xl_animation animation_ = {};          /* still to be played, or played again and again */
    bool isPlaying_ = false;
    bool isCounting_ = false; /* the numbers below are from the last state */
    uint8_t shots_ = 0;
    uint8_t jumps_ = 0;
    int32_t shotsDue_ = 0;
    float pause_ = 0.0F; /* seconds until the next of them */
    Order order_ = Order::None;
    ol::Pace pace_ = ol::Pace::Walk;
    bool isCrouching_ = false;
    bool isHidden_ = false;
    bool isProtected_ = false;
    bool isCuffed_ = false;
    bool hasHandsUp_ = false;
    ol::Vec3 goal_; /* of the last order */
    ol::Vec3 aimedAt_;
    ol::Vec3 push_; /* the speed that they got last */
    uint32_t pushedAt_ = 0;
    uint32_t orderedAt_ = 0;
    uint32_t lateSince_ = 0; /* 0 while they keep up */
    uint32_t seatedAt_ = 0;
    uint32_t jumpedAt_ = 0;
    uint32_t revivedAt_ = 0;
    uint32_t animatedAt_ = 0; /* when the animation was asked for */
    int32_t health_ = 0;      /* in the last frame, or 0 */
};

inline constexpr auto puppetNeeds =
    ol::listOf<ol::personNeeds, ol::Person::healthNeeds, ol::Person::reviveNeeds, ol::Person::enterNeeds,
               ol::Entity::moveNeeds, ol::Entity::velocityNeeds, ol::Entity::invincibleNeeds, ol::Entity::removeNeeds,
               ol::natives::pedWalkTo, ol::natives::pedStopTasks, ol::natives::pedSetGroup, ol::natives::pedVehicle,
               menu::natives::pedIgnoreEvents, menu::natives::entitySetHeading, menu::natives::pedSeat>;

} // namespace lan
