#include "self/story_partner.hpp"

using namespace ol;

namespace {

constexpr uint32_t lucia = 0xd058819f; /* player_lucia */
constexpr uint32_t jason = 0x072b3ff4; /* player_jason */

constexpr Handle nobody = {}; /* the number of a character may be 0, unlike that of a person */

/* Nobody when the player is neither of the two. */
Handle partnerOf(const Player &player) {
    const auto own = menu::natives::storyCharacterOf.call<Handle>(player);
    const auto first = menu::natives::storyCharacterFind.call<Handle>(lucia);
    const auto second = menu::natives::storyCharacterFind.call<Handle>(jason);
    if (own == nobody || first == nobody || second == nobody) {
        return nobody;
    }
    if (own == first) {
        return second;
    }
    return own == second ? first : nobody;
}

} // namespace

bool StoryPartner::isNear() const {
    constexpr float near = 60.0F; /* metres */
    const auto person = menu::natives::storyCharacterPerson.call<Person>(partner_);
    return person && person != Player::current() && person.distanceTo(Player::current()) < near;
}

void StoryPartner::leave(const Player &own) {
    forget();
    partner_ = partnerOf(own);
    wasNear_ = partner_ != nobody && isNear();
}

void StoryPartner::comeBack() {
    if (wasNear_) {
        partner_ = {};
    } else if (partner_ != nobody) {
        isWatching_ = true;
        backAt_ = tickNumber();
    }
}

/* Whoever comes later than that has a reason of their own. */
void StoryPartner::update() {
    constexpr uint32_t framesBetween = 5;
    constexpr uint32_t longest = 150;
    if (!isWatching_ || !isTick(framesBetween)) {
        return;
    }
    if (tickNumber() - backAt_ > longest) {
        forget();
    } else if (!isSentAway_ && isNear()) {
        menu::natives::storyCharacterSendAway.call(partner_);
        isSentAway_ = true;
    }
}

/* The game may bring them again: a mission would wait for them forever. */
void StoryPartner::forget() {
    if (isSentAway_) {
        menu::natives::storyCharacterAllow.call(partner_);
    }
    partner_ = {};
    wasNear_ = false;
    isWatching_ = false;
    isSentAway_ = false;
}
