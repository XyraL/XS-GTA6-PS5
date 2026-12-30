#pragma once

#include "ol/ol.hpp"

/* The game wants the player to be Jason or Lucia, with the other one as the partner. While they are somebody else, an
 * animal for example, it brings the other one along, who then stands there when the player is back in their own body.
 * This sends them away, unless they were near before. */
class StoryPartner {
  public:
    /* Before the player leaves their own body, and once they are back in it. */
    void leave(const ol::Player &own);
    void comeBack();

    /* Call it in every frame. */
    void update();

    void forget();

    static constexpr auto needs = ol::listOf<menu::natives::storyCharacterFind, menu::natives::storyCharacterPerson,
                                             menu::natives::storyCharacterOf, menu::natives::storyCharacterSendAway,
                                             menu::natives::storyCharacterAllow>;

  private:
    [[nodiscard]] bool isNear() const;

    ol::Handle partner_; /* the character, not their body */
    bool wasNear_ = false;
    bool isWatching_ = false;
    bool isSentAway_ = false;
    uint32_t backAt_ = 0;
};
