#include "animations/clip.hpp"
#include "common/open_place.hpp"
#include "self/self.hpp"

using namespace ol;

/* Ride animals: the player becomes the animal, so the game itself lets them steer it, and their own body sits on its
 * back. */

namespace {

/* --- The animals ------------------------------------------------------------------------------- */

enum class Seat : uint8_t { Astride, Flat }; /* the legs hang down, or lie on a back that is close to the ground */

struct Mount {
    const char *name;
    uint64_t model;
    float back;  /* metres above the ground */
    float ahead; /* metres from the middle to where one sits */
    Seat seat = Seat::Astride;
    bool swims = false; /* it lives in the water only */
};

/* NOLINTBEGIN(modernize-use-designated-initializers): a table in the order of Mount */
constexpr Mount mounts[] = {
    {"Alligator", hashOf("crr_alligator_american_m_00"), 0.42F, 0.1F, Seat::Flat},
    {"Crocodile", hashOf("crr_crocodile_american_m_00"), 0.45F, 0.1F, Seat::Flat},
    {"Mutated crocodile", hashOf("crr_crocodile_mutated_m_00"), 0.5F, 0.1F, Seat::Flat},
    {"Two-headed alligator", hashOf("crr_alligator_twohead_m_00"), 0.42F, 0.0F, Seat::Flat},
    {"Horse", hashOf("crm_horse_generic_m_00"), 1.5F, 0.05F},
    {"Bull", hashOf("crm_cattle_holstein_m_00"), 1.5F, 0.1F},
    {"Black bear", hashOf("crm_bear_blackamerican_m_00"), 0.95F, 0.1F},
    {"Polar bear", hashOf("crm_bear_polar_f_00"), 1.3F, 0.1F},
    {"Tiger", hashOf("crm_tiger_bengal_m_00"), 0.95F, 0.1F},
    {"Black panther", hashOf("crm_panther_black_m_00"), 0.7F, 0.1F},
    {"Buck", hashOf("crm_deer_whitetailed_m_00"), 1.0F, 0.05F},
    {"Wild boar", hashOf("crm_boar_wild_m_00"), 0.8F, 0.0F},
    {"Pig", hashOf("crm_pig_yorkshireamerican_m_00"), 0.8F, 0.0F},
    {"Tiger shark (in water)", hashOf("crf_shark_tiger_m_00"), 0.5F, 0.2F, Seat::Astride, true},
    {"Dolphin (in water)", hashOf("crm_dolphin_bottlenosecommon_m_00"), 0.4F, 0.2F, Seat::Astride, true},
};
/* NOLINTEND(modernize-use-designated-initializers) */
constexpr const char *mountNames[] = {
    "Alligator", "Crocodile",     "Mutated crocodile", "Two-headed alligator",   "Horse",
    "Bull",      "Black bear",    "Polar bear",        "Tiger",                  "Black panther",
    "Buck",      "Wild boar",     "Pig",               "Tiger shark (in water)", "Dolphin (in water)",
    nullptr,
};
static_assert(count(mountNames) == count(mounts) + 1, "one name for each animal");

int32_t animal;

/* --- How the player sits ----------------------------------------------------------------------- */

enum class Pose : int32_t { Best, Astride, Flat, CrossLegged, Standing };
constexpr const char *poseNames[] = {"Best for the animal", "Legs down", "On the back",
                                     "Cross-legged",        "Standing",  nullptr};

int32_t pose;
int32_t higher; /* centimetres */
int32_t further;

constexpr IntRange higherRange = {.min = -80, .max = 80, .step = 5, .initial = 0};
constexpr IntRange furtherRange = {.min = -100, .max = 100, .step = 5, .initial = 0};

constexpr Clip crossLegged = {.file = textKeyOf("ambient@scenarios@sit@ground@meditate@male_a@average@base"),
                              .name = textKeyOf("base")};

void doForLong(const Person &person, uint32_t what) {
    constexpr int32_t untilStopped = -1;
    constexpr float anyTime = -1.0F;
    menu::natives::pedDo.call(person, what, untilStopped, 1, 0, anyTime, 0);
}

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
        menu::natives::pedIgnoreEvents.call(rider_, true); /* or they would jump off when they are scared */
        protect();
        attach();
        takePose();
        lostPose_ = false;
        showHelp("Hold on! Steer with the left stick. \"Get off\" is in the menu, under Ride animals.");
    }

    /* The game takes a rider off when something hits them hard. They are back on in the same frame, and sit as before a
     * moment later. */
    void holdOn() {
        constexpr uint32_t checkFrames = 30;
        const bool isTime = frameNumber() % checkFrames == 0;
        if (!menu::natives::entityAttached.call<bool>(rider_)) {
            protect();
            attach();
            lostPose_ = true;
        } else if (isTime) {
            protect();
            lostPose_ = lostPose_ || (menu::natives::pedIsDown.call<uint32_t>(rider_) & 1U) != 0;
        }
        if (isTime && lostPose_) {
            lostPose_ = false;
            attach();
            takePose();
        }
    }

    /* How far the middle of the animal is above the ground. In water, or on a slope, the height says little. */
    static float middleOf(const Entity &entity) {
        constexpr float highest = 2.5F; /* metres */
        const float height = entity.height();
        return height > 0.0F && height < highest ? height : clamp(-propBounds(entity).min.z, 0.0F, highest);
    }

    /* A person's middle is a metre above what they sit or stand on. */
    [[nodiscard]] Vec3 saddle() const {
        constexpr float personMiddle = 1.0F;
        constexpr float metres = 0.01F;
        const float back = mount_->swims ? mount_->back : mount_->back - middle_;
        return {
            .y = mount_->ahead + (static_cast<float>(further) * metres),
            .z = back + personMiddle + (static_cast<float>(higher) * metres),
        };
    }

    void attach() const {
        constexpr int32_t noPart = -1;
        constexpr int32_t usualOrder = 2;
        constexpr Vec3 straight = {};
        menu::natives::entityAttach.call(rider_, Player::current(), noPart, saddle(), straight, false, false, false,
                                         false, usualOrder);
    }

    void takePose() {
        Pose wanted = static_cast<Pose>(pose);
        if (wanted == Pose::Best) {
            wanted = mount_->seat == Seat::Flat ? Pose::Flat : Pose::Astride;
        }
        loader_.cancel();
        rider_.stop();
        switch (wanted) {
        case Pose::Best:
        case Pose::Astride:
            doForLong(rider_, textKeyOf("sit_ledge"));
            break;
        case Pose::Flat:
            doForLong(rider_, textKeyOf("sit_ground"));
            break;
        case Pose::CrossLegged:
            loader_.load(crossLegged);
            break;
        case Pose::Standing:
            break;
        }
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
    float middle_ = 0.0F;
    bool lostPose_ = false; /* they were off, or fell over */
    ClipLoader loader_{[] {
        constexpr float blend = 0.3F; /* seconds */
        if (ride().rider_) {
            crossLegged.play(ride().rider_, blend, true);
        }
    }};
};

Ride &Ride::ride() {
    static constinit Ride only;
    return only;
}

constexpr Setting settings[] = {
    {"ride_animal", animal, mountNames, 0},
    {"ride_pose", pose, poseNames, 0},
    {"ride_higher", higher, higherRange},
    {"ride_further", further, furtherRange},
};

constexpr auto saddleNeeds =
    listOf<menu::natives::playerBecome, natives::entityKeep, personNeeds, Entity::removeNeeds, Entity::moveNeeds,
           Entity::invincibleNeeds, menu::natives::entityAttach, menu::natives::entityDetach,
           menu::natives::entityAttached, menu::natives::pedDo, menu::natives::pedIgnoreEvents,
           menu::natives::pedCanRagdoll, menu::natives::pedIsDown, menu::natives::pedSwimming, natives::pedStopTasks, natives::entityHeight>;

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
    Choice("Pose", pose, poseNames)
        .onChange([] { Ride::ride().changePose(); })
        .needs(needs<saddleNeeds, clipNeeds>),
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
