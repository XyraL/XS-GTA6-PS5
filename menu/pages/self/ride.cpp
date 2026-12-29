#include "animations/clip.hpp"
#include "common/open_place.hpp"
#include "common/skeleton.hpp"
#include "self/self.hpp"

using namespace ol;

/* Ride animals: the player becomes the animal, so the game itself lets them steer it, and their own body sits on its
 * back. */

namespace {

/* --- The animals ------------------------------------------------------------------------------- */

struct Mount {
    const char *name;
    uint64_t model;
    float back;         /* metres above the ground */
    float ahead;        /* metres from the middle to where one sits */
    bool swims = false; /* it lives in the water only */
};

/* NOLINTBEGIN(modernize-use-designated-initializers): a table in the order of Mount */
constexpr Mount mounts[] = {
    {"Alligator", hashOf("crr_alligator_american_m_00"), 0.42F, 0.1F},
    {"Crocodile", hashOf("crr_crocodile_american_m_00"), 0.45F, 0.1F},
    {"Mutated crocodile", hashOf("crr_crocodile_mutated_m_00"), 0.5F, 0.1F},
    {"Two-headed alligator", hashOf("crr_alligator_twohead_m_00"), 0.42F, 0.0F},
    {"Horse", hashOf("crm_horse_generic_m_00"), 1.5F, 0.05F},
    {"Bull", hashOf("crm_cattle_holstein_m_00"), 1.5F, 0.1F},
    {"Black bear", hashOf("crm_bear_blackamerican_m_00"), 0.95F, 0.1F},
    {"Polar bear", hashOf("crm_bear_polar_f_00"), 1.3F, 0.1F},
    {"Tiger", hashOf("crm_tiger_bengal_m_00"), 0.95F, 0.1F},
    {"Black panther", hashOf("crm_panther_black_m_00"), 0.7F, 0.1F},
    {"Buck", hashOf("crm_deer_whitetailed_m_00"), 1.0F, 0.05F},
    {"Wild boar", hashOf("crm_boar_wild_m_00"), 0.8F, 0.0F},
    {"Pig", hashOf("crm_pig_yorkshireamerican_m_00"), 0.8F, 0.0F},
    {"Tiger shark (in water)", hashOf("crf_shark_tiger_m_00"), 0.5F, 0.2F, true},
    {"Dolphin (in water)", hashOf("crm_dolphin_bottlenosecommon_m_00"), 0.4F, 0.2F, true},
};
/* NOLINTEND(modernize-use-designated-initializers) */
constexpr const char *mountNames[] = {
    "Alligator",
    "Crocodile",
    "Mutated crocodile",
    "Two-headed alligator",
    "Horse",
    "Bull",
    "Black bear",
    "Polar bear",
    "Tiger",
    "Black panther",
    "Buck",
    "Wild boar",
    "Pig",
    "Tiger shark (in water)",
    "Dolphin (in water)",
    nullptr,
};
static_assert(count(mountNames) == count(mounts) + 1, "one name for each animal");

int32_t animal;

/* --- How the player sits ----------------------------------------------------------------------- */

/* All of these are clips. What people do of themselves, such as sit_ledge, belongs to a place in the world: they stay
 * there in the air while the animal walks away. */
struct Pose {
    Clip still;
    Clip walking;
    Clip running;
    float hips; /* metres above what they sit or stand on */
};

constexpr float sittingHips = 0.1F;
constexpr float standingHips = 0.95F;

constexpr Pose always(const char *file, float hips) {
    const Clip clip = {.file = textKeyOf(file), .name = textKeyOf("base")};
    return {.still = clip, .walking = clip, .running = clip, .hips = hips};
}

/* As on a quad bike: a leg on each side, no foot on the ground, and the hands in front. */
constexpr uint32_t onQuad = textKeyOf("gameplay@vehicles@motorbike@in_seat@quad@default@front@normal@base");
constexpr uint32_t onMovingQuad =
    textKeyOf("gameplay@vehicles@motorbike@in_seat@quad@default@front@normal@moving@base");

constexpr Pose poses[] = {
    {
        .still = {.file = onQuad, .name = textKeyOf("still")},
        .walking = {.file = onMovingQuad, .name = textKeyOf("sit_slow")},
        .running = {.file = onMovingQuad, .name = textKeyOf("sit_fast")},
        .hips = sittingHips,
    },
    always("ambient@scenarios@sit@ledge@male_a@average@base", sittingHips),
    always("ambient@scenarios@sit@ground@male_a@average@base", sittingHips),
    always("ambient@scenarios@sit@ground@meditate@male_a@average@base", sittingHips),
    always("ambient@scenarios@stand@armscrossed@male_a@average@base", standingHips),
};
constexpr const char *poseNames[] = {"Riding", "Legs down", "On the back", "Cross-legged", "Standing", nullptr};
static_assert(count(poseNames) == count(poses) + 1, "one name for each pose");

int32_t pose;
int32_t higher; /* centimetres */
int32_t further;

constexpr IntRange higherRange = {.min = -80, .max = 80, .step = 5, .initial = 0};
constexpr IntRange furtherRange = {.min = -100, .max = 100, .step = 5, .initial = 0};

/* --- The ride ---------------------------------------------------------------------------------- */

class Ride {
  public:
    void start() {
        const Player player = Player::current();
        const Mount &chosen = mounts[animal];
        if (rider_) {
            showHelp("Get off first.");
        } else if (isInAnotherBody()) {
            showHelp("Return to your own body first.");
        } else if (chosen.swims && !menu::natives::pedSwimming.call<bool>(player)) {
            showHelp("Swim out into the water first, or it cannot live.");
        } else {
            wanted_ = &chosen;
            askedAt_ = frameNumber();
            playAsAnimal(chosen.model);
        }
    }

    void getOff() {
        if (!rider_) {
            showHelp("You are not riding.");
            return;
        }
        constexpr float beside = 1.3F; /* metres */
        const Player onAnimal = Player::current();
        const Vec3 place = openPlaceAlong(onAnimal, onAnimal.right().horizontal() * beside);
        const Person rider = rider_;
        letGo();
        rider.setPosition(place);
        endPlayingAsAnimal();
    }

    void update() {
        constexpr uint32_t longest = 600; /* frames */
        loader_.update();
        if (wanted_ != nullptr) {
            if (isPlayingAsAnimal() && Player::current().model() == wanted_->model) {
                sitUp();
            } else if (frameNumber() - askedAt_ > longest) {
                wanted_ = nullptr;
            }
        }
        if (!rider_.handle()) {
            return;
        }
        if (!rider_) {
            forget();
            showHelp("Your body is gone. Load your save to get it back.");
        } else if (!isPlayingAsAnimal()) { /* it ended on another page */
            letGo();
        } else {
            holdOn();
        }
    }

    /* After a change on the page. */
    void adjust() {
        if (rider_) {
            attach();
        }
    }

    void changePose() {
        if (rider_) {
            attach();
            takePose();
        }
    }

    void forget() {
        loader_.cancel();
        rider_ = {};
        mount_ = nullptr;
        wanted_ = nullptr;
    }

    static Ride &ride();

  private:
    void sitUp() {
        rider_ = bodyLeftBehind();
        mount_ = wanted_;
        wanted_ = nullptr;
        if (!rider_) {
            forget();
            return;
        }
        middle_ = middleOf(Player::current());
        hips_ = {};
        menu::natives::pedIgnoreEvents.call(rider_, true); /* or they would jump off when they are scared */
        putOn();
        showHelp("Hold on! Steer with the left stick. \"Get off\" is in the menu, under Ride animals.");
    }

    /* Whatever they did before could hold them where they are, so that ends first. */
    void putOn() {
        rider_.stop();
        protect();
        measureHips();
        attach();
        takePose();
        putOnAt_ = frameNumber();
    }

    /* The game takes a rider off when something hits them hard. They are back on in the same frame. */
    void holdOn() {
        constexpr uint32_t checkFrames = 30;
        constexpr uint32_t pause = 15; /* before they are put on anew once more */
        const uint32_t now = frameNumber();
        const bool isTime = now % checkFrames == 0;
        const bool isAttached = menu::natives::entityAttached.call<bool>(rider_);
        const bool isDown = isTime && (menu::natives::pedIsDown.call<uint32_t>(rider_) & 1U) != 0;
        if ((!isAttached || isDown || isLeftBehind()) && now - putOnAt_ >= pause) {
            menu::natives::entityDetach.call(rider_, true, true);
            putOn();
            return;
        }
        if (!isAttached) {
            attach();
        }
        if (isTime) {
            protect();
            if (hasStoppedPosing()) {
                loader_.load(clip_);
            }
        }
        goAlong();
        settle();
    }

    /* They count as attached, and still hang somewhere in the air. */
    [[nodiscard]] bool isLeftBehind() const {
        constexpr float slack = 1.0F; /* metres; the two do not move in the same moment */
        return rider_.distanceTo(Player::current()) > saddle().length() + slack;
    }

    /* How far the middle of the animal is above the ground. In water, or on a slope, the height says little. */
    static float middleOf(const Entity &entity) {
        constexpr float highest = 2.5F; /* metres */
        const float height = entity.height();
        return height > 0.0F && height < highest ? height : clamp(-propBounds(entity).min.z, 0.0F, highest);
    }

    [[nodiscard]] static const Pose &chosenPose() { return poses[pose]; }

    /* Where their middle goes, so that the hips are on the back of the animal in every pose. */
    [[nodiscard]] Vec3 saddle() const {
        constexpr float metres = 0.01F;
        const float back = mount_->swims ? mount_->back : mount_->back - middle_;
        const Vec3 place = {
            .y = mount_->ahead + (static_cast<float>(further) * metres),
            .z = back + chosenPose().hips + (static_cast<float>(higher) * metres),
        };
        return place - hips_;
    }

    void measureHips() {
        constexpr float farthest = 1.3F; /* metres; anything else is no body */
        Vec3 found;
        if (findBoneInside(rider_, textKeyOf("SKEL_Pelvis"), found) && found.length() < farthest) {
            hips_ = found;
        }
    }

    /* Their hips move until they are in the new pose, and the saddle with them. */
    void settle() {
        constexpr uint32_t settleFrames = 45;
        constexpr uint32_t framesBetween = 3;
        constexpr float little = 0.02F; /* metres */
        if (!isSettling_ || frameNumber() % framesBetween != 0) {
            return;
        }
        const Vec3 before = hips_;
        measureHips();
        if (before.distance(hips_) > little) {
            attach();
        } else {
            hips_ = before;
        }
        isSettling_ = frameNumber() - posedAt_ < settleFrames;
    }

    void attach() const {
        constexpr int32_t noPart = -1;
        constexpr int32_t usualOrder = 2;
        constexpr Vec3 straight = {};
        menu::natives::entityAttach.call(rider_, Player::current(), noPart, saddle(), straight, false, false, false,
                                         false, usualOrder);
    }

    void takePose() {
        clip_ = chosenPose().still;
        isNewPose_ = true;
        loader_.load(clip_);
    }

    /* Once the clip is loaded. */
    void play() {
        constexpr float blend = 0.3F; /* seconds */
        if (!rider_) {
            return;
        }
        clip_.play(rider_, blend, true);
        wasSeenPosing_ = false;
        missed_ = 0;
        if (isNewPose_) {
            isNewPose_ = false;
            isSettling_ = true;
            posedAt_ = frameNumber();
        }
    }

    /* They sit still, or go along with the steps of the animal. */
    void goAlong() {
        constexpr uint32_t checkFrames = 10;
        constexpr int32_t enough = 2;   /* checks, so that one bump changes nothing */
        constexpr float walking = 0.5F; /* metres per second */
        constexpr float running = 4.0F;
        if (frameNumber() % checkFrames != 0 || isNewPose_) {
            return;
        }
        const float speed = Player::current().speed();
        const Pose &chosen = chosenPose();
        const Clip &wanted = speed > running ? chosen.running : speed > walking ? chosen.walking : chosen.still;
        changes_ = wanted == clip_ ? 0 : changes_ + 1;
        if (changes_ >= enough) {
            changes_ = 0;
            clip_ = wanted;
            loader_.load(clip_);
        }
    }

    /* Something else made them move. */
    bool hasStoppedPosing() {
        constexpr int32_t enough = 2; /* checks; it is also at 0 when it begins anew */
        if (clip_.progress(rider_) > 0.0F) {
            wasSeenPosing_ = true;
            missed_ = 0;
            return false;
        }
        missed_++;
        return wasSeenPosing_ && missed_ >= enough;
    }

    /* The two of them can only end together, so nothing hurts them, and nothing knocks them over: that is how a rider
     * falls off. The game forgets this now and then. */
    void protect() const {
        const Player onAnimal = Player::current();
        rider_.setInvincible(true);
        onAnimal.setInvincible(true);
        menu::natives::pedCanRagdoll.call(rider_, false);
        menu::natives::pedCanRagdoll.call(onAnimal, false);
    }

    void letGo() {
        const Person rider = rider_;
        forget();
        menu::natives::entityDetach.call(rider, true, true);
        menu::natives::pedIgnoreEvents.call(rider, false);
        menu::natives::pedCanRagdoll.call(rider, true);
        rider.stop();
        rider.setInvincible(isPlayerProtected());
    }

    Person rider_; /* the player's own body */
    const Mount *mount_ = nullptr;
    const Mount *wanted_ = nullptr; /* while it loads */
    uint32_t askedAt_ = 0;
    uint32_t putOnAt_ = 0;
    float middle_ = 0.0F; /* of the animal, above the ground */
    Vec3 hips_;           /* of the rider, from their own middle */
    Clip clip_;           /* what they play, or will once it is loaded */
    uint32_t posedAt_ = 0;
    int32_t changes_ = 0; /* checks in a row that wanted another clip */
    int32_t missed_ = 0;  /* checks in a row without the clip */
    bool wasSeenPosing_ = false;
    bool isNewPose_ = false;
    bool isSettling_ = false;
    ClipLoader loader_{[] { ride().play(); }};
};

Ride &Ride::ride() {
    static constinit Ride only;
    return only;
}

constexpr Setting settings[] = {
    {"ride_animal", animal, mountNames, 0},
    {"ride_sit", pose, poseNames, 0},
    {"ride_higher", higher, higherRange},
    {"ride_further", further, furtherRange},
};

constexpr auto saddleNeeds =
    listOf<menu::natives::playerBecome, natives::entityKeep, personNeeds, Entity::removeNeeds, Entity::moveNeeds,
           Entity::invincibleNeeds, menu::natives::entityAttach, menu::natives::entityDetach,
           menu::natives::entityAttached, menu::natives::pedIgnoreEvents, menu::natives::pedCanRagdoll,
           menu::natives::pedIsDown, menu::natives::pedSwimming, natives::pedStopTasks, natives::entityHeight,
           natives::entityVelocity, natives::entityBone, menu::natives::entityBonePosition,
           menu::natives::animationProgress, clipNeeds>;

constexpr Item items[] = {
    Choice("Animal", animal, mountNames)
        .icon(icons::people)
        .onConfirm([] { Ride::ride().start(); })
        .needs(needs<saddleNeeds>)
        .about("Cross puts you on its back; you steer it, and nothing hurts either of you"),
    Action("Get off", [] { Ride::ride().getOff(); })
        .icon(icons::cross)
        .needs(needs<saddleNeeds>)
        .about("You stand beside it, and it is gone at once"),
    Toggle("Attack with R2", attacksAsAnimal)
        .needs(needs<animalAttackNeeds>)
        .about("Hold R2 and the animal runs at whoever is in front of you and bites them"),
    Section("How I sit"),
    Choice("Pose", pose, poseNames).onChange([] { Ride::ride().changePose(); }).needs(needs<saddleNeeds>),
    Number("Higher or lower", higher, higherRange, " cm")
        .onChange([] { Ride::ride().adjust(); })
        .about("If you float above the animal or sink into it"),
    Number("Forward or back", further, furtherRange, " cm").onChange([] { Ride::ride().adjust(); }),
};

} // namespace

const Feature rideFeature = {
    .settings = settings,
    .init = [] { Ride::ride().forget(); },
    .frame = [] { Ride::ride().update(); },
};

const Page ridePage = {.title = "Ride animals", .items = items};
