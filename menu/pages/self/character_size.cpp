#include "self/character_size.hpp"

#include "common/entity_size.hpp"
#include "common/fixed_list.hpp"
#include "common/skeleton.hpp"
#include "common/topple.hpp"
#include "misc/camera_mount.hpp"
#include "world/disasters.hpp"

using namespace ol;

namespace {

constexpr int32_t normal = 100;

int32_t ownPercent = normal; /* of the normal size */
int32_t othersPercent = normal;
bool isMixed;
bool isHeavy = true;
bool isFaster = true;
bool cameraMoves = true;

/* The first one works on V3. The others are there for a version of the game that takes no notice of it. */
enum class Way : int32_t {
    Auto,   /* the first that works */
    Normal, /* the normal pose, from which the game works out all others; the bones for whom that is not enough */
    Bones,  /* only the bones of each person, after the game has worked them out */
    Object, /* the whole person, as with vehicles */
    Shared, /* only the normal pose */
};
constexpr const char *wayNames[] = {"Auto", "1", "2", "3", "4", nullptr};
int32_t wantedWay;
Way way = Way::Normal; /* the one in use */

constexpr uint32_t leavingTicks = 15; /* until those that nobody wants any more are normal again */
constexpr float nearby = 60.0F;       /* metres; further away nobody sees whose bones are wrong */

float factorOf(int32_t percent) {
    return static_cast<float>(percent) / static_cast<float>(normal);
}

bool isAbout(float value, float wanted) {
    constexpr float off = 0.01F;
    return __builtin_fabsf(value - wanted) < off;
}

/* --- The normal pose -------------------------------------------------------------------------- */

constexpr float sole = 0.03F; /* metres below the bones of a foot */

/* Working this out goes through all bones, so it is kept. */
struct Stand {
    /* What somebody stands, sits or lies on. */
    static constexpr int32_t touching = 8;

    NormalPose pose;
    float ownHeight = 0.0F; /* of the first bone, from the middle of the person */
    float ground = -1.0F;
    int32_t bones[touching] = {-1, -1, -1, -1, -1, -1, -1, -1};

    static const Stand &of(const NormalPose &pose) {
        static constexpr Stand usual;
        static Stand known[128];
        static int32_t next;
        if (!pose) {
            return usual;
        }
        for (const Stand &one : known) {
            if (one.pose == pose) {
                return one;
            }
        }
        constexpr uint32_t names[touching] = {
            textKeyOf("SKEL_L_Foot"), textKeyOf("SKEL_R_Foot"), textKeyOf("SKEL_L_Toe0"), textKeyOf("SKEL_R_Toe0"),
            textKeyOf("SKEL_L_Hand"), textKeyOf("SKEL_R_Hand"), textKeyOf("SKEL_Pelvis"), textKeyOf("SKEL_Head")};
        Stand &added = known[next];
        next = (next + 1) % count(known);
        added = {.pose = pose, .ownHeight = pose.ownHeight(), .ground = pose.ground()};
        pose.find(names, added.bones, touching);
        return added;
    }

    /* Of the first bone, for somebody who grows from the ground and not from the middle. */
    [[nodiscard]] float heightWith(float factor) const { return ground + ((ownHeight - ground) * factor); }
};

/* The normal pose of a model, and everybody who has it. */
struct Shared {
    Stand stand;
    float factor = 1.0F;
    uint32_t seenAt = 0;
    bool isPlayers = false;

    /* Leaves it alone when the model is gone, or when somebody else has changed it. The game may have loaded it again,
     * and then it is normal. */
    void resize(float wanted) {
        const NormalPose &pose = stand.pose;
        if (!pose.isThere()) {
            return;
        }
        const float now = pose.size();
        const bool isOurs = isAbout(now, factor);
        if ((isOurs && factor == wanted) || (!isOurs && !isAbout(now, 1.0F))) {
            return;
        }
        factor = wanted;
        pose.set(factor, stand.heightWith(factor));
    }
};

FixedList<Shared, 256> sharedPoses;

Shared *sharedOf(const Stand &stand) {
    for (Shared &known : sharedPoses) {
        if (known.stand.pose == stand.pose) {
            return &known;
        }
    }
    if (!stand.pose || sharedPoses.isFull()) {
        return nullptr;
    }
    /* Another size than normal is from an earlier start of the menu. */
    sharedPoses.add({.stand = stand, .factor = stand.pose.size()});
    return &sharedPoses[sharedPoses.size() - 1];
}

/* One look at each of them is enough for everybody who has it. Returns whether the player decides about it. */
bool wantShared(const Stand &stand, float factor, bool isPlayers) {
    Shared *const shared = sharedOf(stand);
    if (shared == nullptr || (shared->isPlayers && !isPlayers)) {
        return shared != nullptr;
    }
    if (shared->seenAt != tickNumber() || shared->factor != factor) {
        shared->resize(factor);
    }
    shared->seenAt = tickNumber();
    shared->isPlayers = isPlayers;
    return isPlayers;
}

void letSharedGo(bool all) {
    for (int32_t i = sharedPoses.size() - 1; i >= 0; i--) {
        Shared &shared = sharedPoses[i];
        if (all || tickNumber() - shared.seenAt > leavingTicks) {
            shared.resize(1.0F);
            sharedPoses.remove(i);
        }
    }
}

/* --- One person ------------------------------------------------------------------------------- */

/* As the thread of the camera needs it. */
struct Target {
    uintptr_t object = 0;
    uint32_t id = 0; /* somebody else can take the place at any time */
    KnownPose pose;
    EntitySize own; /* what the game had there */
    float factor = 1.0F;
    float ownHeight = 0.0F;
    float ground = -1.0F;
    int32_t bones[Stand::touching] = {};
    bool isPlayers = false;
    bool isSeated = false;
    bool isNear = false;
    Way way = Way::Bones;
    uint32_t seenAt = 0;

    [[nodiscard]] bool isThere() const {
        return memory::read<uint8_t>(object + values::entityKind.get()) == static_cast<uint8_t>(EntityKind::Person) &&
               memory::read<uint32_t>(object + values::entityId.get()) == id;
    }

    /* How much higher somebody is drawn when only the size of the whole person changes. */
    [[nodiscard]] float lift() const { return (ownHeight - ground) * (factor - 1.0F); }
};

using Targets = FixedList<Target, 384>;

Targets targets;
Handover<Targets> handover;
Lifts lifts;

/* What was written to somebody's first bone. The game does not work out everybody for each picture, and nobody may grow
 * twice. For one thread at a time. */
class Marks {
  public:
    struct Mark {
        uintptr_t object = 0;
        float size = 0.0F;
        float height = 0.0F;
        float ownHeight = 0.0F; /* without any change */
        uint32_t usedAt = 0;
        uint32_t changedAt = 0; /* tick */
    };

    /* The one of this person, or one that nobody has used for the longest time. */
    Mark &of(uintptr_t object) {
        constexpr uint32_t spread = 2654435761U;
        constexpr uint32_t tries = 16;
        const uint32_t start = (static_cast<uint32_t>(object >> 4U) * spread) >> 22U;
        Mark *oldest = &marks_[start];
        for (uint32_t i = 0; i < tries; i++) {
            Mark &mark = marks_[(start + i) % static_cast<uint32_t>(count(marks_))];
            if (mark.object == object) {
                oldest = &mark;
                break;
            }
            oldest = mark.usedAt < oldest->usedAt ? &mark : oldest;
        }
        if (oldest->object != object) {
            *oldest = {.object = object};
        }
        oldest->usedAt = ++time_;
        return *oldest;
    }

  private:
    Mark marks_[1024];
    uint32_t time_ = 0;
};
Marks marks;

/* How well it goes, for the log. */
enum class Fit : uint8_t {
    None,  /* nothing to work with, or too far away */
    Ready, /* the game has made the right size of the normal pose */
    Fixed, /* the bones had to be changed */
};

/* The height that the first bone has without any change. It is from the normal pose, or from the animation. */
float ownHeightOf(const Target &target, const Pose &pose, const PosedBone &root) {
    const Stand stand = {.ownHeight = target.ownHeight, .ground = target.ground};
    const bool isFromNormal = isAbout(root.place.z, stand.heightWith(root.size.x)) ||
                              (pose.normal() && isAbout(root.place.z, pose.normal().height()));
    return isFromNormal ? target.ownHeight : root.place.z;
}

/* What the person grows from. On their feet that is the ground, but somebody who lies there has the middle on it. */
float groundOf(const Target &target, const Pose &pose, const PosedBone &root, float ownHeight) {
    constexpr float seat = 0.15F;  /* metres below the first bone */
    constexpr float step = 0.15F;  /* metres that the feet leave the ground in each step */
    constexpr float lying = 0.45F; /* and that nobody can lift them while standing */
    if (target.isSeated) {
        return target.ownHeight - seat;
    }
    bool isKnown = false;
    float lowest = 0.0F;
    for (const int32_t bone : target.bones) {
        const int32_t index = pose.indexOf(bone);
        if (index >= 0) {
            const float height = ownHeight + ((pose.inPerson(index).place.z - root.place.z) / root.size.x) - sole;
            lowest = isKnown && lowest < height ? lowest : height;
            isKnown = true;
        }
    }
    const float above = isKnown ? lowest - target.ground : 0.0F;
    return target.ground + (above * clamp((above - step) / (lying - step), 0.0F, 1.0F));
}

/* The first bone says how big the person is already. */
Fit resizeBones(const Target &target) {
    constexpr float least = 0.01F;
    constexpr float most = 100.0F;
    constexpr uint32_t lately = 5; /* ticks */
    const Pose pose = target.pose.now(target.object);
    const PosedBone root = pose ? pose.inPerson(0) : PosedBone{};
    if (!(root.size.x > least && root.size.x < most)) {
        return Fit::None;
    }
    Marks::Mark &mark = marks.of(target.object);
    const bool isOurs = mark.size == root.size.x && mark.height == root.place.z;
    const float ownHeight = isOurs ? mark.ownHeight : ownHeightOf(target, pose, root);
    const float ground = groundOf(target, pose, root, ownHeight);
    const float height = ground + ((ownHeight - ground) * target.factor);
    const float more = target.factor / root.size.x;
    if (isAbout(more, 1.0F) && isAbout(height, root.place.z)) {
        return isOurs && tickNumber() - mark.changedAt < lately ? Fit::Fixed : Fit::Ready;
    }
    if (!target.isNear) {
        return Fit::None;
    }
    for (int32_t i = 0; i < pose.count(); i++) {
        PosedBone bone = pose.inPerson(i);
        bone.place.x *= more;
        bone.place.y *= more;
        bone.place.z = height + ((bone.place.z - root.place.z) * more);
        bone.size.x *= more;
        bone.size.y *= more;
        bone.size.z *= more;
        pose.setInPerson(i, bone);
    }
    const PosedBone changed = pose.inPerson(0);
    mark.size = changed.size.x;
    mark.height = changed.place.z;
    mark.ownHeight = ownHeight;
    mark.changedAt = tickNumber();
    return Fit::Fixed;
}

Fit resize(const Target &target) {
    if (target.way == Way::Object) {
        target.own.plus(target.factor - 1.0F).writeTo(target.object);
        lifts.lift(target.object, target.lift());
        return Fit::Ready;
    }
    return resizeBones(target);
}

/* The menu's frame and the camera's update may come at the same time, and then one of them is enough. */
bool isTaken;

struct Counted {
    int32_t ready = 0;
    int32_t fixed = 0;
    int32_t none = 0;
    Fit player = Fit::None;
};
Counted counted;

void resizeAll(const Targets &all) {
    if (__atomic_exchange_n(&isTaken, true, __ATOMIC_ACQUIRE)) {
        return;
    }
    Counted now;
    for (const Target &target : all) {
        const Fit fit = target.isThere() ? resize(target) : Fit::None;
        if (target.isPlayers) {
            now.player = fit;
        } else {
            now.ready += fit == Fit::Ready ? 1 : 0;
            now.fixed += fit == Fit::Fixed ? 1 : 0;
            now.none += fit == Fit::None ? 1 : 0;
        }
    }
    counted = now;
    __atomic_store_n(&isTaken, false, __ATOMIC_RELEASE);
}

Target *targetOf(uintptr_t object) {
    for (Target &known : targets) {
        if (known.object == object) {
            return &known;
        }
    }
    return nullptr;
}

/* For somebody new. When it is full, somebody close by goes before somebody far away. */
Target *addTarget(uintptr_t object, bool isNear) {
    Target *free = nullptr;
    if (targets.add({})) {
        free = &targets[targets.size() - 1];
    } else if (isNear) {
        for (Target &known : targets) {
            free = known.isNear ? free : &known;
        }
    }
    if (free != nullptr) {
        *free = {.object = object};
    }
    return free;
}

void letTargetsGo(bool all) {
    for (int32_t i = targets.size() - 1; i >= 0; i--) {
        Target &target = targets[i];
        const uint32_t age = tickNumber() - target.seenAt;
        if (!all && age <= leavingTicks) {
            continue;
        }
        target.factor = 1.0F;
        if (age > 2 * leavingTicks || !target.isThere()) {
            targets.remove(i);
        }
    }
}

/* --- Who has which size ----------------------------------------------------------------------- */

/* The same person always gets the same one. */
float mixedFactor(uint32_t number) {
    constexpr float sizes[] = {0.25F, 0.4F, 0.6F, 1.5F, 2.2F, 3.5F};
    constexpr uint32_t spread = 2654435761U;
    return sizes[((number * spread) >> 16U) % static_cast<uint32_t>(count(sizes))];
}

/* Asking the console about somebody's memory takes a while, so a crowd is not looked at all at once. */
constexpr int32_t mostLooks = 60;
int32_t looksLeft;
Vec3 center; /* where the player is */

void want(const Person &person, float factor, bool isPlayers) {
    const uintptr_t object = person.object();
    if (object == 0) {
        return;
    }
    const auto id = memory::read<uint32_t>(object + values::entityId.get());
    const bool isNear = isPlayers || objectPosition(object).distanceSquared(center) < nearby * nearby;
    Target *known = targetOf(object);
    KnownPose pose = known != nullptr && known->id == id ? known->pose : KnownPose{};
    if (poses::isFound() && !pose.now(object)) {
        if (looksLeft <= 0 && !isPlayers) {
            return; /* next time */
        }
        looksLeft--;
        pose = KnownPose::of(object);
    }
    const Stand &stand = Stand::of(pose.now(object).normal());
    const bool isSeated = static_cast<bool>(person.vehicle());
    const bool isMixedHere = isMixed && !isPlayers;
    float wanted = isMixedHere ? mixedFactor(stand.pose ? stand.pose.number() : id) : factor;
    if ((way == Way::Normal || way == Way::Shared) && stand.pose) {
        const bool isOfPlayer = wantShared(stand, isPlayers && isSeated && wanted > 1.0F ? 1.0F : wanted, isPlayers);
        wanted = isMixedHere && isOfPlayer ? mixedFactor(id) : wanted;
    }
    if (way == Way::Shared) {
        return;
    }
    if (known == nullptr) {
        known = addTarget(object, isNear);
    }
    if (known == nullptr) {
        return;
    }
    if (known->id != id) {
        known->own = EntitySize::ownOf(object);
    }
    known->id = id;
    known->pose = pose;
    known->factor = isSeated && wanted > 1.0F ? 1.0F : wanted; /* no giant fits into a car */
    known->ownHeight = stand.ownHeight;
    known->ground = stand.ground;
    __builtin_memcpy(known->bones, stand.bones, sizeof stand.bones);
    known->isPlayers = isPlayers;
    known->isSeated = isSeated;
    known->isNear = isNear;
    known->way = way;
    known->seenAt = tickNumber();
}

void wantOther(const Entity &person) {
    want(person.asPerson(), factorOf(othersPercent), false);
}

bool isAnyWanted() {
    return ownPercent != normal || othersPercent != normal || isMixed;
}

/* --- The log ---------------------------------------------------------------------------------- */

uint32_t askedAt;

void startCheck() {
    askedAt = tickNumber();
}

const char *nameOf(Fit fit) {
    return fit == Fit::Ready ? "ready" : (fit == Fit::Fixed ? "fixed" : "none");
}

/* Says twice after each change how it went, for somebody with a version of the game on which it does not work. */
void check() {
    constexpr uint32_t ticksBetween = 30;
    constexpr uint32_t logged[] = {60, 300};
    const uint32_t age = tickNumber() - askedAt;
    if (!isTick(ticksBetween)) {
        return;
    }
    for (const uint32_t when : logged) {
        if (age < when || age >= when + ticksBetween) {
            continue;
        }
        char line[96];
        TextWriter own(line);
        own.append("my size: ", ownPercent, "%, way ", static_cast<int32_t>(way), ", ");
        poses::writePath(own);
        own.append(", ", nameOf(counted.player));
        log(line);
        TextWriter others(line);
        others.append("other sizes: ", othersPercent, "%, ", counted.ready, " ready, ", counted.fixed, " fixed, ",
                      counted.none, " not, ", sharedPoses.size(), " bodies");
        log(line);
    }
}

/* Goes over to another way once everybody is normal again. */
bool isWayReady() {
    const Way automatic = poses::isOver() ? Way::Object : Way::Normal;
    const Way wanted = static_cast<Way>(wantedWay) == Way::Auto ? automatic : static_cast<Way>(wantedWay);
    if (wanted == way) {
        return true;
    }
    letSharedGo(true);
    letTargetsGo(true);
    if (targets.isEmpty()) {
        way = wanted;
    }
    return false;
}

/* --- A giant's steps -------------------------------------------------------------------------- */

constexpr const OffsetId *stepNeeds = needs<characterSize::needs, Topple::needs, menu::natives::entityWake>;

Topple topple;
float shaking; /* what is left of the last step */
float powerOfStep;

void trample(const Entity &entity) {
    const Person person = entity.asPerson();
    if (person.isAlive() && person.isOut() && person.isStreetLife() && person != Player::current()) {
        topple.start(person);
    }
}

/* They jump up, and away from the foot. */
void bump(const Entity &vehicle) {
    constexpr float upwards = 1.4F; /* metres per second, for each time that the player is taller */
    constexpr float aside = 1.0F;
    constexpr float most = 5.0F;
    if (!vehicle.isStreetLife() || vehicle.asVehicle() == Player::current().lastVehicle()) {
        return;
    }
    const float power = powerOfStep < most ? powerOfStep : most;
    const Vec3 away = (vehicle.position() - Player::current().position()).horizontal().normalized();
    menu::natives::entityWake.call(vehicle);
    vehicle.setVelocity(vehicle.velocity() + (away * (aside * power)) + Vec3{.z = upwards * power});
}

void stepDown(float factor) {
    constexpr float personReach = 0.9F; /* metres, for each time that the player is taller */
    constexpr float vehicleReach = 1.2F;
    constexpr float strongest = 4.0F;
    powerOfStep = factor - 1.0F;
    shaking = powerOfStep < strongest ? powerOfStep : strongest;
    eachNear(EntityKind::Person, personReach * factor, trample);
    eachNear(EntityKind::Vehicle, vehicleReach * factor, bump);
}

/* One foot is down when it gets lower than the other one. */
void feelSteps(const Player &player, float factor) {
    constexpr float heavy = 1.5F;
    constexpr float slowest = 0.7F; /* metres per second */
    constexpr float higher = 0.03F; /* metres */
    constexpr float fading = 4.0F;  /* each second */
    static int32_t lower;
    if (shaking > 0.0F) {
        groundShake::useNow(shaking);
        shaking -= fading * frameSeconds();
    }
    topple.update();
    Vec3 left;
    Vec3 right;
    if (!isHeavy || !areKnown(stepNeeds) || factor < heavy || player.velocity().horizontalLength() < slowest ||
        !findBoneInside(player, textKeyOf("SKEL_L_Foot"), left) ||
        !findBoneInside(player, textKeyOf("SKEL_R_Foot"), right)) {
        return;
    }
    const float apart = left.z - right.z;
    const int32_t now = apart > higher ? 1 : (apart < -higher ? -1 : lower);
    if (now != lower && lower != 0) {
        stepDown(factor);
    }
    lower = now;
}

/* Adds to what the animation does, or takes away from it, so that the steps fit the legs. */
void fitSpeed(const Player &player, float factor) {
    constexpr float slowest = 0.3F; /* metres per second */
    constexpr float fastest = 8.0F; /* on foot; what the menu adds must not add to itself */
    constexpr float falling = 4.0F;
    constexpr float least = 0.4F; /* nobody wants to wait for somebody even smaller */
    constexpr float most = 5.0F;
    const Vec3 velocity = player.velocity();
    const Vec3 along = velocity.horizontal();
    const float speed = along.length();
    if (!isFaster || speed < slowest || velocity.z > falling || velocity.z < -falling ||
        menu::natives::pedSwimming.call<bool>(player) || menu::natives::pedJumping.call<bool>(player) ||
        (menu::natives::pedIsDown.call<uint32_t>(player) & 1U) != 0) {
        return;
    }
    const float counted = speed < fastest ? 1.0F : fastest / speed;
    player.moveBy(along * (counted * (clamp(factor, least, most) - 1.0F) * frameSeconds()));
}

/* --- All of it -------------------------------------------------------------------------------- */

void frame() {
    constexpr float radius = 120.0F; /* metres */
    constexpr uint32_t ticksBetween = 5;
    const Player player = Player::current();
    if (!isAnyWanted() && sharedPoses.isEmpty() && targets.isEmpty()) {
        return;
    }
    if (player && isAnyWanted()) {
        poses::look(player);
        looksLeft = mostLooks;
        center = player.position();
        const float own = factorOf(ownPercent);
        if (isWayReady() && (poses::isFound() || poses::isOver())) {
            want(player, own, true); /* also with the normal size, so that nobody else changes it */
            if ((othersPercent != normal || isMixed) && isTick(ticksBetween)) {
                eachNear(EntityKind::Person, radius, wantOther);
            }
        }
        check();
        if (ownPercent != normal && !player.vehicle()) {
            fitSpeed(player, own);
            feelSteps(player, own);
        }
    }
    letSharedGo(false);
    letTargetsGo(false);
    handover.write(targets);
    resizeAll(targets);
}

/* The size is not a setting, so that a new start of the menu always begins with normal people. */
void reset() {
    ownPercent = normal;
    othersPercent = normal;
    isMixed = false;
    wantedWay = 0;
    way = Way::Normal;
    counted = {};
    shaking = 0.0F;
    sharedPoses.clear();
    targets.clear();
    handover.write(targets);
    topple.forget();
    poses::forget();
}

/* --- The page --------------------------------------------------------------------------------- */

constexpr IntRange sizeRange = {.min = 10, .max = 500, .step = 10, .initial = normal};

constexpr Setting settings[] = {
    {"character_size_heavy", isHeavy, true},
    {"character_size_speed", isFaster, true},
    {"character_size_camera", cameraMoves, true},
};

constexpr const OffsetId *sizeNeeds = needs<characterSize::needs>;

constexpr Item items[] = {
    Number("My size (%)", ownPercent, sizeRange)
        .onChange([](const Item & /*item*/) { startCheck(); })
        .needs(sizeNeeds)
        .about("How big you look; you still fit through doors, and bullets hit you as always"),
    Number("Everybody else (%)", othersPercent, sizeRange)
        .onChange([](const Item & /*item*/) { startCheck(); })
        .needs(sizeNeeds)
        .about("Everybody within 120 m, also those who drive by"),
    Toggle("A mix of giants and tiny people", isMixed)
        .onChange([](const Item & /*item*/) { startCheck(); })
        .needs(sizeNeeds)
        .about("Everybody else gets a size of their own, from very small to very big"),
    Action("Normal size",
           [] {
               ownPercent = normal;
               othersPercent = normal;
               isMixed = false;
           })
        .needs(sizeNeeds),
    Section("As a giant"),
    Toggle("Heavy steps", isHeavy)
        .needs(stepNeeds)
        .about("The ground shakes, and people and cars at your feet go flying"),
    Toggle("Speed that fits my size", isFaster)
        .needs(needs<characterSize::needs, menu::natives::pedSwimming, menu::natives::pedJumping,
                     menu::natives::pedIsDown>)
        .about("Long legs walk faster, and short ones slower"),
    Toggle("Camera that fits my size", cameraMoves)
        .needs(sizeNeeds)
        .about("Further away and higher for a giant, close to the ground when tiny"),
    Section("If something is wrong"),
    Choice("How it is done", wantedWay, wayNames)
        .onChange([](const Item & /*item*/) { startCheck(); })
        .needs(sizeNeeds)
        .about("Try 4 when people flicker, and 2 or 3 when no size changes at all"),
};

} // namespace

bool characterSize::isOn() {
    return !targets.isEmpty();
}

void characterSize::apply() {
    resizeAll(handover.latest());
}

characterSize::View characterSize::view(bool isFirstPerson) {
    const Player player = Player::current();
    if (!player || (ownPercent == normal && targets.isEmpty())) {
        return {};
    }
    const uintptr_t object = player.object();
    const Target *const own = targetOf(object);
    const float factor = cameraMoves && own != nullptr && !own->isSeated ? own->factor : 1.0F;
    const float ground = own != nullptr ? own->ground : Target{}.ground;
    constexpr float eyes = 1.65F; /* metres above the ground */
    View view = {.object = object,
                 .factor = factor,
                 .ground = ground,
                 .head = ground + (eyes * factor),
                 .isFirstPerson = isFirstPerson,
                 .since = clockMicroseconds()};
    Vec3 head;
    if (isFirstPerson && factor != 1.0F && findBoneInside(player, textKeyOf("SKEL_Head"), head)) {
        view.head = head.z;
    }
    return view;
}

const Feature characterSizeFeature = {.settings = settings, .init = reset, .frame = frame};

const Page characterSizePage = {.title = "Character Size", .items = items};
