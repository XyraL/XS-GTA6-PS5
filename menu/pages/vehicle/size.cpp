#include "vehicle/size.hpp"

#include "misc/camera_mount.hpp"
#include "vehicle/drawing.hpp"

#include "common/entity_size.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

namespace {

constexpr int32_t normal = 100;

int32_t percent = normal; /* of the normal size */
bool isForAll;
bool isOnWheels = true;

/* The first one works on V3. The other one is there for a version of the game that takes no notice of it. */
enum class Way : int32_t { Object, Copies };
constexpr const char *wayNames[] = {"Normal", "Another way", nullptr};
int32_t way;

/* --- What the game keeps --------------------------------------------------------------------- */

/* The directions and the place of something, one after the other. */
struct Placed {
    Vec3 right;
    Vec3 forward;
    Vec3 up;
    Vec3 place;

    /* Whether both point the same way. */
    [[nodiscard]] bool isLike(const Placed &other) const {
        constexpr float most = 0.1F;
        return right.distance(other.right) < most && forward.distance(other.forward) < most &&
               up.distance(other.up) < most;
    }
};

constexpr int32_t mostCopies = 4;

/* One vehicle, as the thread of the camera needs it. */
struct Target {
    uintptr_t object = 0;
    uint32_t id = 0;                   /* another vehicle can take its place at any time */
    EntitySize own;                    /* what the game had there */
    float more = 0.0F;                 /* than the normal size, which is 1 */
    float lift = 0.0F;                 /* metres, as it grows from its middle and not from the ground */
    int32_t frames = 0;                /* until it is forgotten */
    uintptr_t copies[mostCopies] = {}; /* of where it is, in what it is drawn with */

    [[nodiscard]] EntitySize size() const { return more != 0.0F ? own.plus(more) : own; }

    [[nodiscard]] bool isThere() const {
        return memory::read<uint8_t>(object + values::entityKind.get()) == static_cast<uint8_t>(EntityKind::Vehicle) &&
               memory::read<uint32_t>(object + values::entityId.get()) == id;
    }
};

using Targets = FixedList<Target, 96>;

Targets targets;
Handover<Targets> handover;

/* --- For each picture ------------------------------------------------------------------------ */

Lifts lifts;

/* Whether the size of the first vehicle is still what it was made last, at the camera's update and in the menu's frame:
 * this tells when the game writes it again. */
struct Check {
    uint32_t looks = 0;
    uint32_t kept = 0;

    void look(const Target &target) {
        const bool isKept = memory::read<float>(EntitySize::acrossOf(target.object)) == target.size().across;
        __atomic_add_fetch(&looks, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&kept, isKept ? 1 : 0, __ATOMIC_RELAXED);
    }

    void clear() {
        __atomic_store_n(&looks, 0, __ATOMIC_RELAXED);
        __atomic_store_n(&kept, 0, __ATOMIC_RELAXED);
    }

    void write(TextWriter &out) const {
        out.append(__atomic_load_n(&kept, __ATOMIC_RELAXED), "/", __atomic_load_n(&looks, __ATOMIC_RELAXED));
    }
};
Check atCamera;
Check atFrame;

/* The menu's frame and the camera's update may come at the same time, and then one of them is enough. */
class Turn {
  public:
    Turn() : isOurs_(!__atomic_exchange_n(&isTaken_, true, __ATOMIC_ACQUIRE)) {}
    ~Turn() {
        if (isOurs_) {
            __atomic_store_n(&isTaken_, false, __ATOMIC_RELEASE);
        }
    }
    Turn(const Turn &) = delete;
    Turn &operator=(const Turn &) = delete;
    Turn(Turn &&) = delete;
    Turn &operator=(Turn &&) = delete;

    explicit operator bool() const { return isOurs_; }

  private:
    static inline bool isTaken_;
    bool isOurs_;
};

/* The game may have moved it or used the memory again since it was found. */
void resizeCopy(const Target &target, uintptr_t copy) {
    const auto own = memory::read<Placed>(target.object + values::entityRight.get());
    if (memory::read<Placed>(copy).isLike(own)) {
        memory::write<float>(copy + offsetof(Placed, forward) + offsetof(Vec3, w), target.size().across);
        memory::write<float>(copy + offsetof(Placed, up) + offsetof(Vec3, w), target.size().upwards);
    }
}

void resize(const Target &target) {
    for (const uintptr_t copy : target.copies) {
        if (copy != 0) {
            resizeCopy(target, copy);
        }
    }
    target.size().writeTo(target.object);
    lifts.lift(target.object, target.lift);
}

} // namespace

bool size::isOn() {
    return !targets.isEmpty();
}

void size::apply() {
    const Turn turn;
    if (!turn) {
        return;
    }
    const Targets now = handover.read();
    bool isFirst = true;
    for (const Target &target : now) {
        if (!target.isThere()) {
            continue;
        }
        if (isFirst) {
            atCamera.look(target);
            isFirst = false;
        }
        resize(target);
    }
}

namespace {

/* Also in the menu's frame, for a picture that the game starts before the camera is done. */
void applyEarly() {
    const Turn turn;
    if (!turn) {
        return;
    }
    bool isFirst = true;
    for (const Target &target : targets) {
        if (!target.isThere()) {
            continue;
        }
        if (isFirst) {
            atFrame.look(target);
            isFirst = false;
        }
        resize(target);
    }
}

/* --- Copies of where it is ------------------------------------------------------------------- */

/* A part of memory that is surely there: it ends with the page, unless more of it is known. */
struct Area {
    uintptr_t start;
    uintptr_t end;
};

Area areaOf(uintptr_t start, uintptr_t known, uintptr_t wanted) {
    constexpr uintptr_t page = 0x4000;
    const uintptr_t pageEnd = (start | (page - 1)) + 1;
    const uintptr_t wantedEnd = start + wanted < pageEnd ? start + wanted : pageEnd;
    return {.start = start, .end = wantedEnd > start + known ? wantedEnd : start + known};
}

/* Returns how many there are now. */
int32_t findIn(const Area &area, const Placed &own, uintptr_t (&copies)[mostCopies], int32_t count) {
    constexpr uintptr_t step = sizeof(Vec3);
    for (uintptr_t at = area.start; at + sizeof(Placed) <= area.end && count < mostCopies; at += step) {
        if (memory::read<Placed>(at).isLike(own)) {
            copies[count++] = at;
        }
    }
    return count;
}

struct Areas {
    Area data, owner, drawing;
};

Areas areasOf(uintptr_t object) {
    const VehicleDrawing found = drawingOf(object);
    return {
        .data = found.data ? areaOf(found.data, 0x10, 0x400) : Area{},
        .owner = found.owner ? areaOf(found.owner, 0x30, 0x400) : Area{},
        .drawing = found.drawing ? areaOf(found.drawing, 0x850, 0x1000) : Area{},
    };
}

void findCopies(Target &target) {
    const auto own = memory::read<Placed>(target.object + values::entityRight.get());
    const Areas areas = areasOf(target.object);
    int32_t count = findIn(areas.data, own, target.copies, 0);
    count = findIn(areas.owner, own, target.copies, count);
    findIn(areas.drawing, own, target.copies, count);
}

/* --- Which vehicles -------------------------------------------------------------------------- */

constexpr int32_t leavingFrames = 10; /* with their normal size, before they are forgotten */

void want(const Entity &vehicle) {
    const uintptr_t object = vehicle.object();
    if (object == 0) {
        return;
    }
    const float more = (static_cast<float>(percent) / static_cast<float>(normal)) - 1.0F;
    Target target = {
        .object = object,
        .id = memory::read<uint32_t>(object + values::entityId.get()),
        .more = more,
        .lift = isOnWheels ? -propBounds(vehicle).min.z * more : 0.0F,
        .frames = leavingFrames,
    };
    if (static_cast<Way>(way) == Way::Copies) {
        findCopies(target);
    }
    for (Target &known : targets) {
        if (known.object == object) {
            target.own = known.id == target.id ? known.own : EntitySize::ownOf(object);
            known = target;
            return;
        }
    }
    if (!targets.isFull()) {
        target.own = EntitySize::ownOf(object);
        targets.add(target);
    }
}

/* Those that nobody wants any more get their own size back. */
void letGo() {
    for (int32_t i = targets.size() - 1; i >= 0; i--) {
        Target &target = targets[i];
        if (target.frames == leavingFrames) {
            continue;
        }
        target.more = 0.0F;
        target.lift = 0.0F;
        if (target.frames <= 0 || !target.isThere()) {
            targets.remove(i);
        }
    }
}

/* --- The log --------------------------------------------------------------------------------- */

/* Says once after each change how it went, for somebody with a version of the game on which it does not work. */

constexpr uint32_t checkFrames = 90;
uint32_t askedAt;
bool isAsked;

void startCheck() {
    askedAt = tickNumber();
    isAsked = percent != normal;
    atCamera.clear();
    atFrame.clear();
}

/* Such as "o160": in which of them, and how far from its start. */
void writePlace(TextWriter &out, uintptr_t copy, const Areas &areas) {
    const struct {
        char name;
        const Area &area;
    } parts[] = {{'c', areas.data}, {'o', areas.owner}, {'d', areas.drawing}};
    for (const auto &part : parts) {
        if (copy >= part.area.start && copy < part.area.end) {
            out.append(" ", part.name, Hex{copy - part.area.start});
            return;
        }
    }
}

void showCheck() {
    if (!isAsked || targets.isEmpty() || tickNumber() - askedAt < checkFrames) {
        return;
    }
    isAsked = false;
    Target first = targets[0];
    char result[96];
    TextWriter out(result);
    out.append("vehicle size: way ", way + 1, ", kept ");
    atCamera.write(out);
    out.append(" ");
    atFrame.write(out);
    out.append(", copies");
    findCopies(first);
    const Areas areas = areasOf(first.object);
    for (const uintptr_t copy : first.copies) {
        if (copy != 0) {
            writePlace(out, copy, areas);
        }
    }
    if (first.copies[0] == 0) {
        out.append(" none");
    }
    log(result);
}

void frame() {
    constexpr float radius = 150.0F; /* metres */
    if (percent == normal && targets.isEmpty()) {
        return;
    }
    for (Target &target : targets) {
        target.frames--;
    }
    if (percent != normal) {
        want(Player::current().lastVehicle());
        if (isForAll) {
            eachNear(EntityKind::Vehicle, radius, want);
        }
    }
    letGo();
    handover.write(targets);
    applyEarly();
    showCheck();
}

/* The vehicles of an earlier start of the menu are not known here. The size is not a setting, so that a new start of
 * the menu always begins with normal ones. */
void reset() {
    percent = normal;
    isForAll = false;
    way = 0;
    targets.clear();
    handover.write(targets);
    isAsked = false;
}

/* --- The page -------------------------------------------------------------------------------- */

constexpr IntRange sizeRange = {.min = 20, .max = 600, .step = 10, .initial = normal};

constexpr Setting settings[] = {
    {"vehicle_size_on_wheels", isOnWheels, true},
};

constexpr const OffsetId *sizeNeeds = needs<size::needs>;

constexpr Item items[] = {
    Number("Vehicle size (%)", percent, sizeRange)
        .onChange([](const Item & /*item*/) { startCheck(); })
        .needs(sizeNeeds)
        .about("Of the vehicle you use or used last; only the look, it drives and hits things as always"),
    Toggle("Wheels on the road", isOnWheels)
        .needs(sizeNeeds)
        .about("Moves it up or down, so that a giant is not half in the ground"),
    Toggle("All vehicles near me", isForAll).needs(sizeNeeds).about("Everybody within 150 m drives a giant or a toy"),
    Action("Normal size",
           [] {
               percent = normal;
               startCheck();
           })
        .needs(sizeNeeds),
    Choice("How it is done", way, wayNames)
        .onChange([](const Item & /*item*/) { startCheck(); })
        .needs(needs<size::needs, menu::addresses::vehicleDrawing>)
        .about("Only try the other one when the size does not change at all"),
};

} // namespace

const Feature sizeFeature = {.settings = settings, .init = reset, .frame = frame};

const Page sizePage = {.title = "Vehicle Size", .items = items};
