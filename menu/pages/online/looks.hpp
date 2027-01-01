#pragma once

#include "common/parts.hpp"
#include "ol/ol.hpp"

/* What people look like, as the numbers that go to the others. */
namespace lan {

/* Tells the others when the player looks different. Call it in every frame. */
void tellLook(const ol::Player &player);
void forgetLook();

/* Whether the game has this model for a person. */
bool isPerson(uint64_t model);

/* Somebody from the street who is always the same one for the same player. */
uint64_t standInFor(const char *name, uint32_t tries);

/* Puts the clothes and the body of another player on somebody, one after the other. */
class Dresser {
  public:
    /* Returns false while it still works on somebody else. */
    bool start(const ol::Person &person, const xl_look &look);
    void update();
    void stop();

    [[nodiscard]] bool isBusy() const { return static_cast<bool>(list_); }

  private:
    ol::Person person_;
    PartList list_; /* open while the clothes load */
    ol::Outfit outfit_;
    uint32_t since_ = 0;
};

} // namespace lan
