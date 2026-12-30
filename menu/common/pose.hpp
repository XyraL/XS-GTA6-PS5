#pragma once

#include "ol/ol.hpp"

/*
 * The bones of people and animals. The game has the normal pose of each model, which everybody with that model shares,
 * and works out from it and from the animation where the bones of each person are, again for each picture.
 *
 * What is where comes from the notes of VISE (MIT licence), which are for another version of the game. So nothing here
 * is taken for granted: all of it must fit together, and memory is only touched when the console says that it is there.
 */

/* One bone, seen from the one that it hangs on or from the middle of the person. */
struct PosedBone {
    ol::Vec3 turn; /* a quaternion */
    ol::Vec3 place;
    ol::Vec3 size;
};
static_assert(sizeof(PosedBone) == 0x30, "it must match the game");

/* The normal pose of a model. */
class NormalPose {
  public:
    NormalPose() = default;

    /* Empty when there is none at that address. */
    static NormalPose at(uintptr_t address);

    explicit operator bool() const { return bones_ != 0; }
    bool operator==(const NormalPose &) const = default;

    /* The first bone, which all others hang on. */
    [[nodiscard]] float size() const;
    [[nodiscard]] float height() const;
    void set(float size, float height) const;

    /* As the game had it, also when somebody has changed it. */
    [[nodiscard]] float ownHeight() const;

    /* How high the ground is for somebody who stands on it, from the middle of the person: about -1 metre. */
    [[nodiscard]] float ground() const;

    /* Whether it is still there. */
    [[nodiscard]] bool isThere() const { return at(address_) == *this; }

    /* Which bones have these names. The number is -1 where there is none. */
    void find(const uint32_t *names, int32_t *numbers, int32_t many) const;

    /* The same number for everybody who shares it. */
    [[nodiscard]] uint32_t number() const { return static_cast<uint32_t>(address_ >> 4U); }

  private:
    friend class KnownPose;

    uintptr_t address_ = 0;
    uintptr_t bones_ = 0;
    uintptr_t inverses_ = 0; /* for each bone, from the person to the bone */
    int32_t count_ = 0;
};

/* Where the bones of one person are now. Good for this frame only. */
class Pose {
  public:
    Pose() = default;

    /* Empty when there is none at that address. */
    static Pose at(uintptr_t address);

    explicit operator bool() const { return bones_ != 0; }

    /* That have a place. The first is the one that all others hang on. */
    [[nodiscard]] int32_t count() const { return count_; }
    [[nodiscard]] PosedBone fromParent(int32_t index) const;
    [[nodiscard]] PosedBone inPerson(int32_t index) const;
    void setInPerson(int32_t index, const PosedBone &bone) const;

    /* For a number from natives::entityBone, or -1. */
    [[nodiscard]] int32_t indexOf(int32_t number) const;

    [[nodiscard]] const NormalPose &normal() const { return normal_; }

  private:
    friend class KnownPose;

    [[nodiscard]] uintptr_t placeInPerson(int32_t index) const;

    uintptr_t bones_ = 0;
    uintptr_t indices_ = 0;
    int32_t count_ = 0;
    int32_t numbers_ = 0; /* of all bones, also those without a place */
    NormalPose normal_;
};

/* A pose that was found before, and the way to it. A few reads tell whether all of it is still in its place, so that
 * the console need not be asked about the memory of a whole crowd in each frame. */
class KnownPose {
  public:
    KnownPose() = default;

    /* Asks the console. Empty when the object has no pose. */
    static KnownPose of(uintptr_t object);

    explicit operator bool() const { return static_cast<bool>(pose_); }

    /* Empty when the game has moved something since then. For the same object, while it is there, on any thread. */
    [[nodiscard]] Pose now(uintptr_t object) const;

  private:
    uintptr_t next_ = 0;
    uintptr_t state_ = 0;
    uint32_t groups_ = 0;
    Pose pose_;
};

/* Where the game keeps the pose of a person is the same for everybody, and is looked for once. */
namespace poses {

/* Looks a bit further in each frame, until it is found or there is nothing left to look at. */
void look(const ol::Person &person);
bool isFound();
bool isOver(); /* and nothing was found */

/* Empty before it is found. For the object of a person, on any thread. */
Pose of(uintptr_t object);

/* Such as "f0 10", for a log. */
void writePath(ol::TextWriter &out);

void forget();

inline constexpr auto needs =
    ol::listOf<ol::natives::entityBone, menu::natives::entityBonePosition, ol::addresses::entityObject>;

} // namespace poses
