#pragma once

#include "common/fixed_list.hpp"

/* Whether somebody in that seat has a gun of the vehicle in their hands. */
bool isGunSeat(const ol::Vehicle &vehicle, int32_t seat);

/* Lets guards shoot out of a vehicle. Not everybody obeys the same order there: it depends on the seat and on what they
 * carry. So whoever does not shoot after a moment gets another one. */
class RideFight {
  public:
    static constexpr int32_t most = 16;

    /* Call it twice a second. An order is only given for another target, or when the last one did nothing. */
    void attack(const ol::Person &guard, const ol::Person &target);

    /* Call it in each frame. */
    void watch();

    /* Returns false when they had no order. */
    bool forget(const ol::Person &guard);
    void forgetAll() { riders_.clear(); }

  private:
    enum class Way : uint8_t { DriveBy, VehicleGun, Attack };

    struct Rider {
        ol::Person guard;
        ol::Person target;
        Way way = Way::DriveBy;
        bool hasShot = false;
        uint32_t givenAt = 0;
        uint32_t shotAt = 0;
    };

    [[nodiscard]] static bool isPossible(Way way, bool hasGunSeat);
    [[nodiscard]] static Way nextWay(Way way, bool hasGunSeat);
    [[nodiscard]] static bool isBusy(const Rider &rider);
    static void order(Rider &rider);

    FixedList<Rider, most> riders_;
};
