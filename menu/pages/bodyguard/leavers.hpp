#pragma once

#include "ol/ol.hpp"

#include "common/fixed_list.hpp"

/* People who were guards, until they are out of the world. They have no weapons, and do not fight the player. */
class Leavers {
  public:
    /* They walk off, and are deleted when they are far away. */
    void letGo(const ol::Person &person);

    /* Deletes them at once, and again when the game did not do it. Returns false when there is nobody. */
    bool remove(const ol::Person &person);

    /* Call it in every frame. */
    void update();

    void forgetAll() { leavers_.clear(); }

  private:
    struct Leaver {
        ol::Person person;
        bool isDeleted = false;
        int32_t tries = 0;
    };

    void add(const Leaver &leaver);

    FixedList<Leaver, 32> leavers_;
};
