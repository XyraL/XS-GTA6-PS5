#include "bodyguard/followers.hpp"

#include "animations/people.hpp"
#include "common/fight.hpp"
#include "common/open_place.hpp"

using namespace ol;

namespace {

enum class Crew : uint8_t { Missing, Outside, Member };

/* Whether somebody is in the player's crew, and whether there is one at all. */
Crew crewWith(const Person &person) {
    const auto crew = natives::playerCrew.call<Handle>(Player::current());
    if (crew == Handle{}) {
        return Crew::Missing;
    }
    return natives::playerCrew.call<Handle>(person) == crew ? Crew::Member : Crew::Outside;
}

} // namespace

Followers::Follower *Followers::find(const Person &person) {
    for (int32_t i = followers_.size() - 1; i >= 0; i--) {
        if (followers_[i].person == person) {
            return &followers_[i];
        }
        if (!followers_[i].person) {
            followers_.remove(i);
        }
    }
    return followers_.add({.person = person, .seenAt = person.position()}) ? followers_.end() - 1 : nullptr;
}

void Followers::forget(const Person &person) {
    for (int32_t i = followers_.size() - 1; i >= 0; i--) {
        if (followers_[i].person == person) {
            followers_.remove(i);
        }
    }
}

void Followers::look(Follower &follower) {
    constexpr float step = 0.3F; /* metres */
    const Vec3 place = follower.person.position();
    follower.stood = place.distance(follower.seenAt) < step ? follower.stood + 1 : 0;
    follower.seenAt = place;
}

/* Nobody in the crew obeys it: they do what the game tells them. */
void Followers::run(Follower &follower, const Player &player) {
    constexpr float apart = 1.5F; /* metres, so that they do not run into the player */
    constexpr float nearGoal = 2.0F;
    constexpr int32_t patience = 4; /* calls; something was in the way, or made them stop */
    const Vec3 way = (follower.person.position() - player.position()).horizontal();
    const float length = way.horizontalLength();
    const Vec3 goal = length > apart ? player.position() + (way * (apart / length)) : player.position();
    const Pace pace = paceFor(length);
    const bool isNew = !follower.isRunning;
    const bool isStopped = follower.stood >= patience;
    if (isNew || isStopped) {
        natives::pedLeaveCrew.call(follower.person);
        follower.person.stop();
        follower.stood = 0;
    } else if (goal.distance(follower.goal) < nearGoal && pace == follower.pace) {
        return;
    }
    follower.isRunning = true;
    follower.goal = goal;
    follower.pace = pace;
    follower.person.walkTo(goal, pace);
}

void Followers::arrive(Follower &follower) {
    follower.isRunning = false;
    follower.stood = 0;
    follower.person.stop();
    follower.person.followPlayer();
}

/* The player used a teleport, for example. */
void Followers::bring(Follower &follower, const Player &player) {
    constexpr float nearest = 3.0F; /* metres */
    constexpr float farthest = 6.0F;
    follower.lost = 0;
    follower.person.setPosition(openPlaceAround(player, nearest, farthest));
    arrive(follower);
}

void Followers::lead(const Person &person) {
    constexpr float beside = 3.5F;   /* metres */
    constexpr float alone = 5.0F;    /* without a crew */
    constexpr float behind = 10.0F;  /* the crew does not need to stay closer */
    constexpr float busy = 40.0F;    /* somebody who dances may go on until then */
    constexpr float tooFar = 120.0F; /* to come on foot */
    constexpr float onGround = 3.0F;
    constexpr int32_t patience = 3; /* calls */
    constexpr int32_t longPatience = 10;
    const Player player = Player::current();
    const float distance = person.distanceTo(player);
    if (distance < busy && animated::isPlaying(person)) {
        forget(person);
        return;
    }
    Follower *const follower = find(person);
    if (!follower) {
        return;
    }
    if (groupOf(person) != PersonGroup::Player) {
        setGroup(person, PersonGroup::Player); /* the game puts them back with their own people now and then */
    }
    const Crew crew = crewWith(person);
    if (crew == Crew::Outside && !follower->isRunning) {
        person.followPlayer();
    }
    if (player.vehicle()) {
        follower->isRunning = false;
        return;
    }
    look(*follower);
    follower->lost = distance > tooFar ? follower->lost + 1 : 0;
    if (follower->isRunning) {
        if (distance < beside) {
            arrive(*follower);
            return;
        }
    } else if (follower->stood < patience || distance < (crew == Crew::Member ? behind : alone)) {
        return;
    }
    if (follower->lost >= longPatience && player.height() < onGround) {
        bring(*follower, player);
    } else {
        run(*follower, player);
    }
}
