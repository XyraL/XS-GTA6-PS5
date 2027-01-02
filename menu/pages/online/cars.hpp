#pragma once

#include "online/axes.hpp"

/* The vehicles that all players see. Each one is moved by the player who drives it, or who drove it last. */
namespace lan {

class Cars {
  public:
    /* Call it in every frame of a game with others. */
    void update(const ol::Player &player);

    /* Removes those of the others. */
    void stop();

    /* They are gone without having been removed, as after a loading screen. */
    void forget();

    /* Empty while it is not here. */
    [[nodiscard]] ol::Vehicle find(uint16_t id) const;

    /* XL_NO_VEHICLE for one that the others do not know. */
    [[nodiscard]] uint16_t idOf(const ol::Vehicle &vehicle) const;

    /* Whether another player moves it. */
    [[nodiscard]] bool isOthers(const ol::Vehicle &vehicle) const;

  private:
    /* One that this player moves. */
    struct Own {
        ol::Vehicle vehicle;
        Axes axes; /* of the last frame */
        uint32_t usedAt = 0;
        bool isMade = false; /* by this menu for somebody else, who has given it away since */
        bool isTold = false; /* the others know what it looks like */
        bool isParked = false;
        uint32_t toldAt = 0;
    };

    /* One that somebody else moves. */
    struct Other {
        uint16_t id = XL_NO_VEHICLE;
        ol::Vehicle vehicle;
        uint32_t build = 0;     /* the number of the one it wears */
        uint32_t waitsFrom = 0; /* when it was tried the last time, or given back */
        uint16_t flags = 0;     /* that it has now */
        bool isMade = false;    /* by this menu, and not a car of this game */
        bool hasInputs = false;
        bool isWrecked = false;
        uint32_t restsUntil = 0; /* it stands where it should, so nobody has to look before this frame */
    };

    void followList();
    void followOwner(Other &other, const ol::online::VehicleNow &now);
    void shareDriven(const ol::Player &player);
    void tellOwn(const ol::Player &player);
    void makeNearest(const ol::Player &player);
    void dress(Other &other, int32_t place);
    static bool isResting(const Other &other, const ol::online::VehicleNow &now);
    void move(Other &other, const ol::online::VehicleNow &now, const ol::Player &player);
    void drop(int32_t place);
    void handOver(int32_t place);
    void release(Other &other);
    static void giveBack(Other &other);
    void letGo(const ol::Vehicle &vehicle, bool isMade);

    [[nodiscard]] int32_t placeOf(uint16_t id) const;
    [[nodiscard]] int32_t placeOf(const ol::Vehicle &vehicle) const;
    [[nodiscard]] int32_t freePlace() const;
    [[nodiscard]] int32_t oldestPlace(const ol::Vehicle &except) const;

    static void made(const ol::Vehicle &vehicle, ol::VehicleResult result);

    Own own_[ol::online::mostVehicles];
    Other others_[XL_MOST_VEHICLES];
    ol::Vehicle kept_; /* made by this menu, and not taken away as the player sat in it */
};

extern Cars cars;

inline constexpr auto carNeeds =
    ol::listOf<ol::vehicleNeeds, ol::Entity::moveNeeds, ol::Entity::velocityNeeds, ol::Entity::invincibleNeeds,
               ol::Entity::removeNeeds, ol::natives::entitySpin, menu::natives::entitySetHeading>;

} // namespace lan
