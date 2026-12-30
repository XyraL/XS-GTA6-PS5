#include "common/pose.hpp"

using namespace ol;

namespace {

float dot(const Vec3 &a, const Vec3 &b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

/* The place after a turn. */
Vec3 turned(const Vec3 &turn, const Vec3 &place) {
    const Vec3 axis = {.x = turn.x, .y = turn.y, .z = turn.z};
    const Vec3 side = cross(axis, place) * 2.0F;
    return place + (side * turn.w) + cross(axis, side);
}

/* First the second one, then the first one. */
Vec3 joined(const Vec3 &first, const Vec3 &second) {
    const Vec3 a = {.x = first.x, .y = first.y, .z = first.z};
    const Vec3 b = {.x = second.x, .y = second.y, .z = second.z};
    Vec3 both = (b * first.w) + (a * second.w) + cross(a, b);
    both.w = (first.w * second.w) - dot(a, b);
    return both;
}

bool isTurn(const Vec3 &turn) {
    constexpr float off = 0.02F;
    const float length = dot(turn, turn) + (turn.w * turn.w);
    return length > 1.0F - off && length < 1.0F + off;
}

/* Of what the game or this menu makes, in all three directions alike. */
bool isSize(const Vec3 &size) {
    constexpr float least = 0.05F;
    constexpr float most = 20.0F;
    constexpr float off = 0.01F;
    return size.x > least && size.x < most && __builtin_fabsf(size.y - size.x) < off * size.x &&
           __builtin_fabsf(size.z - size.x) < off * size.x;
}

/* A bone of the normal pose. */
struct NormalBone {
    Vec3 turn;
    float place[3];
    uint32_t name;
    float size[3];
    uint32_t unknown[6];
    uint16_t unknown2;
    int16_t parent;
    uint32_t unknown3[2];

    [[nodiscard]] Vec3 placeOf() const { return {.x = place[0], .y = place[1], .z = place[2]}; }
    [[nodiscard]] Vec3 sizeOf() const { return {.x = size[0], .y = size[1], .z = size[2]}; }
};
static_assert(sizeof(NormalBone) == 0x50 && offsetof(NormalBone, name) == 0x1c && offsetof(NormalBone, size) == 0x20 &&
                  offsetof(NormalBone, parent) == 0x46,
              "it must match the game");

constexpr int32_t mostBones = 4096;
constexpr uintptr_t bonesField = 0x28;
constexpr uintptr_t inversesField = 0x30;
constexpr uintptr_t countField = 0x6c;
constexpr size_t normalPoseSize = 0x70;

} // namespace

/* --- The normal pose ------------------------------------------------------------------------- */

NormalPose NormalPose::at(uintptr_t address) {
    NormalPose found;
    if (!memory::isMapped(address, normalPoseSize)) {
        return found;
    }
    found.address_ = address;
    found.inverses_ = memory::readPointer(address + inversesField);
    found.count_ = memory::read<uint16_t>(address + countField);
    const uintptr_t bones = memory::readPointer(address + bonesField);
    if (found.count_ < 1 || found.count_ > mostBones || bones % alignof(Vec3) != 0 ||
        !memory::isMapped(bones, sizeof(NormalBone) * static_cast<size_t>(found.count_), memory::MemoryUse::Write)) {
        return {};
    }
    const auto first = memory::read<NormalBone>(bones);
    if (first.parent != -1 || !isTurn(first.turn) || !isSize(first.sizeOf())) {
        return {};
    }
    found.bones_ = bones;
    return found;
}

float NormalPose::size() const {
    return memory::read<float>(bones_ + offsetof(NormalBone, size));
}

float NormalPose::height() const {
    return memory::read<float>(bones_ + offsetof(NormalBone, place) + (2 * sizeof(float)));
}

void NormalPose::set(float size, float height) const {
    const float sizes[] = {size, size, size};
    memory::write<float>(bones_ + offsetof(NormalBone, place) + (2 * sizeof(float)), height);
    memory::writeBytes(bones_ + offsetof(NormalBone, size), sizes, sizeof sizes);
}

void NormalPose::find(const uint32_t *names, int32_t *numbers, int32_t many) const {
    for (int32_t i = 0; i < many; i++) {
        numbers[i] = -1;
    }
    for (int32_t number = 0; number < count_; number++) {
        const auto name = memory::read<uint32_t>(bones_ + (sizeof(NormalBone) * static_cast<size_t>(number)) +
                                                 offsetof(NormalBone, name));
        for (int32_t i = 0; i < many; i++) {
            numbers[i] = names[i] == name ? number : numbers[i];
        }
    }
}

/* The way back from the bone says where it was. */
float NormalPose::ownHeight() const {
    constexpr float normal = 1.0F;
    constexpr float off = 0.001F;
    if (__builtin_fabsf(size() - normal) < off || !memory::isMapped(inverses_, 4 * sizeof(Vec3))) {
        return height();
    }
    const auto upwards = memory::read<Vec3>(inverses_ + (2 * sizeof(Vec3)));
    const auto way = memory::read<Vec3>(inverses_ + (3 * sizeof(Vec3)));
    return -dot(way, upwards);
}

/* Goes along the bones, from each one to those that hang on it. */
float NormalPose::ground() const {
    constexpr float sole = 0.03F;     /* metres below the bones of a foot */
    constexpr float normal = -1.0F;   /* for a grown-up */
    constexpr float farthest = -3.0F; /* anything lower is no foot */
    constexpr int32_t most = 1024;
    constexpr uint32_t feet[] = {textKeyOf("SKEL_L_Foot"), textKeyOf("SKEL_R_Foot"), textKeyOf("SKEL_L_Toe0"),
                                 textKeyOf("SKEL_R_Toe0")};
    static struct {
        Vec3 turn;
        Vec3 place;
    } inPerson[most];
    float lowest = 0.0F;
    float lowestFoot = 0.0F;
    const int32_t count = count_ < most ? count_ : most;
    for (int32_t i = 0; i < count; i++) {
        const auto bone = memory::read<NormalBone>(bones_ + (sizeof(NormalBone) * static_cast<size_t>(i)));
        if (i == 0) {
            inPerson[i] = {.turn = bone.turn, .place = bone.placeOf()};
            inPerson[i].place.z = ownHeight();
        } else if (bone.parent < 0 || bone.parent >= i || !isTurn(bone.turn)) {
            inPerson[i] = inPerson[0];
        } else {
            const auto &parent = inPerson[bone.parent];
            inPerson[i] = {.turn = joined(parent.turn, bone.turn),
                           .place = parent.place + turned(parent.turn, bone.placeOf())};
        }
        const float height = inPerson[i].place.z;
        if (height < farthest) {
            continue;
        }
        lowest = height < lowest ? height : lowest;
        for (const uint32_t foot : feet) {
            lowestFoot = bone.name == foot && height < lowestFoot ? height : lowestFoot;
        }
    }
    const float found = lowestFoot < 0.0F ? lowestFoot : lowest;
    return found < 0.0F ? found - sole : normal;
}

/* --- The pose of one person ------------------------------------------------------------------ */

namespace {

constexpr uintptr_t groupsField = 0x14;
constexpr uintptr_t firstGroup = 0x18;
constexpr size_t poseSize = 0x200;

/* How many bones all parts of a person have, or 0 when this is no pose. */
int32_t bonesOfAllParts(uintptr_t address) {
    constexpr uint32_t mostGroups = 48;
    const auto groups = memory::read<uint32_t>(address + groupsField);
    if (groups < 1 || groups > mostGroups) {
        return 0;
    }
    int32_t count = 0;
    for (uint32_t i = 0; i < groups; i++) {
        const uintptr_t group = memory::readPointer(address + firstGroup + (i * sizeof(uintptr_t)));
        if (group % alignof(uintptr_t) != 0 || !memory::isMapped(group, normalPoseSize)) {
            return 0;
        }
        count += memory::read<uint16_t>(group + countField);
    }
    return count <= mostBones ? count : 0;
}

/* First the bones from their parents, then one more, then those from the middle of the person, then the list. */
uintptr_t listAfter(uintptr_t bones, int32_t count) {
    return bones + (((2 * static_cast<size_t>(count)) + 1) * sizeof(PosedBone));
}

/* Each bone with a place has the next number, and the others have -1. */
bool isList(uintptr_t list, int32_t numbers, int32_t count) {
    int32_t next = 0;
    for (int32_t i = 0; i < numbers; i++) {
        const auto index = memory::read<int16_t>(list + (static_cast<size_t>(i) * sizeof(int16_t)));
        if (index == next) {
            next++;
        } else if (index != -1) {
            return false;
        }
    }
    return next == count;
}

/* Where the number of bones with a place is, once it is known. */
uint32_t foundCountField;

int32_t countAt(uintptr_t address, uintptr_t bones, int32_t numbers, uint32_t field) {
    const auto count = memory::read<int32_t>(address + field);
    if (count < 1 || count > numbers) {
        return 0;
    }
    const uintptr_t list = listAfter(bones, count);
    const size_t size = (list - bones) + (static_cast<size_t>(numbers) * sizeof(int16_t));
    return memory::isMapped(bones, size, memory::MemoryUse::Write) && isList(list, numbers, count) ? count : 0;
}

int32_t findCount(uintptr_t address, uintptr_t bones, int32_t numbers) {
    constexpr uint32_t usual = 0x1d8;
    if (foundCountField != 0) {
        return countAt(address, bones, numbers, foundCountField);
    }
    int32_t count = countAt(address, bones, numbers, usual);
    uint32_t field = usual;
    for (uint32_t other = firstGroup; count == 0 && other < poseSize; other += sizeof(uint32_t)) {
        field = other;
        count = countAt(address, bones, numbers, other);
    }
    foundCountField = count != 0 ? field : 0;
    return count;
}

} // namespace

Pose Pose::at(uintptr_t address) {
    if (address == 0 || address % alignof(uintptr_t) != 0 || !memory::isMapped(address, poseSize)) {
        return {};
    }
    const uintptr_t bones = memory::readPointer(address);
    const int32_t numbers = bones != 0 && bones % alignof(PosedBone) == 0 ? bonesOfAllParts(address) : 0;
    const int32_t count = numbers != 0 ? findCount(address, bones, numbers) : 0;
    if (count == 0) {
        return {};
    }
    Pose found;
    found.normal_ = NormalPose::at(memory::readPointer(address + firstGroup));
    found.bones_ = bones;
    found.indices_ = listAfter(bones, count);
    found.count_ = count;
    found.numbers_ = numbers;
    return found.indexOf(0) == 0 ? found : Pose{};
}

PosedBone Pose::fromParent(int32_t index) const {
    return memory::read<PosedBone>(bones_ + (static_cast<size_t>(index) * sizeof(PosedBone)));
}

uintptr_t Pose::placeInPerson(int32_t index) const {
    return bones_ + ((static_cast<size_t>(count_) + 1 + static_cast<size_t>(index)) * sizeof(PosedBone));
}

PosedBone Pose::inPerson(int32_t index) const {
    return memory::read<PosedBone>(placeInPerson(index));
}

void Pose::setInPerson(int32_t index, const PosedBone &bone) const {
    memory::write<PosedBone>(placeInPerson(index), bone);
}

int32_t Pose::indexOf(int32_t number) const {
    return number >= 0 && number < numbers_
               ? memory::read<int16_t>(indices_ + (static_cast<size_t>(number) * sizeof(int16_t)))
               : -1;
}

/* --- Where it is ----------------------------------------------------------------------------- */

namespace {

/* From the object of a person: a pointer in it, and a pointer in what that one leads to. */
struct Path {
    uint32_t first;
    uint32_t second;
    bool isShort; /* the first one leads there already */

    [[nodiscard]] uintptr_t from(uintptr_t object) const {
        if (!memory::isMapped(object + first, sizeof(uintptr_t))) {
            return 0;
        }
        const uintptr_t next = memory::readPointer(object + first);
        if (isShort || next == 0) {
            return next;
        }
        return memory::isMapped(next + second, sizeof(uintptr_t)) ? memory::readPointer(next + second) : 0;
    }
};

constexpr Path likely = {.first = 0xf0, .second = 0x10, .isShort = false};
constexpr uint32_t pointerSize = sizeof(uintptr_t);
constexpr uint32_t objectSize = 0x1800;
constexpr uint32_t partSize = 0x200;

Path path;
bool isKnown;
bool triedLikely;
uint32_t nextField;

/* Whether it is the pose of this person, and not only of somebody: the game tells where the head is. */
bool belongsTo(const Pose &pose, const Person &person) {
    constexpr float most = 0.25F; /* metres */
    const auto number = natives::entityBone.call<int32_t>(person, textKeyOf("SKEL_Head"));
    if (number < 0) {
        return true;
    }
    const int32_t index = pose.indexOf(number);
    const auto head = menu::natives::entityBonePosition.call<Vec3>(person, number);
    return index >= 0 && pose.inPerson(index).place.distance(head) < most;
}

bool leadsThere(const Path &way, const Person &person) {
    const Pose pose = Pose::at(way.from(person.object()));
    if (!pose || !pose.normal() || !belongsTo(pose, person)) {
        foundCountField = isKnown ? foundCountField : 0;
        return false;
    }
    path = way;
    __atomic_store_n(&isKnown, true, __ATOMIC_RELEASE);
    return true;
}

bool lookFrom(uint32_t first, const Person &person) {
    const uintptr_t object = person.object();
    if (!memory::isMapped(object + first, pointerSize)) {
        return false;
    }
    const uintptr_t next = memory::readPointer(object + first);
    if (next == 0 || next % pointerSize != 0 || !memory::isMapped(next, partSize)) {
        return false;
    }
    if (leadsThere({.first = first, .second = 0, .isShort = true}, person)) {
        return true;
    }
    for (uint32_t second = 0; second < partSize; second += pointerSize) {
        const uintptr_t there = memory::readPointer(next + second);
        if (there != 0 && there % pointerSize == 0 &&
            leadsThere({.first = first, .second = second, .isShort = false}, person)) {
            return true;
        }
    }
    return false;
}

} // namespace

void poses::look(const Person &person) {
    constexpr uint32_t inEachFrame = 24;
    if (isKnown || isOver() || !person || person.object() == 0) {
        return;
    }
    if (!triedLikely) {
        triedLikely = true;
        if (leadsThere(likely, person)) {
            return;
        }
    }
    for (uint32_t i = 0; i < inEachFrame && nextField < objectSize; i++) {
        if (lookFrom(nextField, person)) {
            return;
        }
        nextField += pointerSize;
    }
}

bool poses::isFound() {
    return __atomic_load_n(&isKnown, __ATOMIC_ACQUIRE);
}

bool poses::isOver() {
    return !isKnown && nextField >= objectSize;
}

Pose poses::of(uintptr_t object) {
    return isFound() && object != 0 ? Pose::at(path.from(object)) : Pose{};
}

KnownPose KnownPose::of(uintptr_t object) {
    KnownPose found;
    found.pose_ = poses::of(object);
    if (found.pose_) {
        found.next_ = memory::readPointer(object + path.first);
        found.state_ = path.isShort ? found.next_ : memory::readPointer(found.next_ + path.second);
        found.groups_ = memory::read<uint32_t>(found.state_ + groupsField);
    }
    return found;
}

Pose KnownPose::now(uintptr_t object) const {
    if (!pose_ || memory::readPointer(object + path.first) != next_) {
        return {};
    }
    const uintptr_t state = path.isShort ? next_ : memory::readPointer(next_ + path.second);
    const NormalPose &normal = pose_.normal_;
    const bool isSame = state == state_ && memory::readPointer(state) == pose_.bones_ &&
                        memory::read<uint32_t>(state + groupsField) == groups_ &&
                        memory::read<int32_t>(state + foundCountField) == pose_.count_ &&
                        (!normal || (memory::readPointer(state + firstGroup) == normal.address_ &&
                                     memory::readPointer(normal.address_ + bonesField) == normal.bones_));
    return isSame ? pose_ : Pose{};
}

void poses::writePath(TextWriter &out) {
    if (!isKnown) {
        out.append(isOver() ? "no bones" : "looking");
        return;
    }
    out.append("at ", Hex{path.first});
    if (!path.isShort) {
        out.append(" ", Hex{path.second});
    }
}

void poses::forget() {
    isKnown = false;
    triedLikely = false;
    nextField = 0;
    foundCountField = 0;
}
