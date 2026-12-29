#include "common/door_abi.hpp"
#include "world/world.hpp"

#include "common/fixed_list.hpp"
#include "common/second_press.hpp"

using namespace ol;

namespace {

/* --- Doors ----------------------------------------------------------------------------------- */

bool masterKey;
bool openVaults;
bool noVaultAlarm;

using DoorId = uint64_t;

/* What a script wants from a door. The game has more of these for one door, and the most important one decides. */
struct DoorWish {
    uint32_t decides = 0; /* bits: 1 for whether it is locked */
    uint32_t answers = 0;

    [[nodiscard]] bool decidesLock() const { return (decides & 1U) != 0; }
    [[nodiscard]] bool isLocked() const { return (answers & 1U) != 0; }
};

void setWish(DoorId door, bool decides, bool isLocked) {
    constexpr bool isImportant = true; /* the other kind loses against the locks of missions */
    menu::natives::doorSetLocked.call(door, isImportant, decides, isLocked, !decides);
}

uintptr_t findDoor(DoorId id) {
    auto *const find = menu::addresses::doorFind.function<uintptr_t(DoorId door)>();
    return find && id != 0 ? find(id) : 0;
}

/* How far a door is held open, which also moves the heavy ones that nobody can push. From OpenLeonidaModified (MIT,
 * 2026 VI Emotes Contributors). */
namespace heldDoor {

constexpr uintptr_t wishAt = 0xee; /* a half of a float */
constexpr uintptr_t modeAt = 0x100;
constexpr uint16_t allTheWay = 0x3c00; /* 1.0 */
constexpr uint8_t held = 2;

bool isOpen(uintptr_t door) {
    return memory::read<uint8_t>(door + modeAt) == held && memory::read<uint16_t>(door + wishAt) == allTheWay;
}

void open(uintptr_t door) {
    using SetOpen = void(uintptr_t door, bool evenIfLocked, bool holds, float ratio);
    auto *const setOpen = menu::addresses::doorSetOpen.function<SetOpen>();
    if (setOpen && door != 0 && !isOpen(door)) {
        setOpen(door, true, true, 1.0F);
    }
}

void letGo(uintptr_t door) {
    if (door != 0 && isOpen(door)) {
        memory::write<uint8_t>(door + modeAt, 0);
    }
}

} // namespace heldDoor

class UnlockedDoor {
  public:
    UnlockedDoor() = default;
    explicit UnlockedDoor(DoorId id) : id_(id) {
        const uintptr_t door = findDoor(id);
        before_ = door != 0 ? memory::read<DoorWish>(door + menu::values::doorWish.get()) : DoorWish{};
    }

    [[nodiscard]] DoorId id() const { return id_; }

    void open() const { setWish(id_, true, false); }
    void giveBack() const {
        heldDoor::letGo(findDoor(id_));
        setWish(id_, before_.decidesLock(), before_.isLocked());
    }

  private:
    DoorId id_ = 0;
    DoorWish before_;
};

FixedList<UnlockedDoor, 64> unlockedDoors;

bool isUnlocked(DoorId id) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const UnlockedDoor &door : unlockedDoors) {
        if (door.id() == id) {
            return true;
        }
    }
    return false;
}

using menu::abi::MapName;

/* The game's own function for this makes a door of whatever it is asked about, and crashes for an object that is not
 * from the map. This one only looks. */
DoorId doorIdOf(uintptr_t object) {
    auto *const nameOf = menu::addresses::objectMapName.function<MapName(uintptr_t object)>();
    auto *const numberOf = menu::addresses::doorNumber.function<DoorId(const MapName *name)>();
    if (!nameOf || !numberOf || object == 0) {
        return 0;
    }
    const MapName name = nameOf(object);
    return numberOf(&name);
}

void unlock(uintptr_t object) {
    const DoorId id = doorIdOf(object);
    if (id == 0 || !menu::natives::doorLocked.call<bool>(id)) {
        return;
    }
    if (isUnlocked(id)) {
        setWish(id, true, false); /* a mission locked it again */
        return;
    }
    if (unlockedDoors.isFull()) {
        unlockedDoors[0].giveBack();
        unlockedDoors.remove(0);
    }
    const UnlockedDoor door(id);
    unlockedDoors.add(door);
    door.open();
}

/* Only what was locked: the other doors stay as they are. */
void openVault(uintptr_t object) {
    unlock(object);
    const DoorId id = doorIdOf(object);
    if (id != 0 && isUnlocked(id)) {
        heldDoor::open(findDoor(id));
    }
}

void updateDoors() {
    constexpr uint32_t frames = 20;
    constexpr float reach = 6.0F;       /* metres */
    constexpr float vaultReach = 12.0F; /* a vault is often behind bars */
    if (masterKey || openVaults) {
        if (frameNumber() % frames == 0) {
            eachObjectNear(EntityKind::Object, openVaults ? vaultReach : reach, openVaults ? openVault : unlock);
        }
        return;
    }
    for (const UnlockedDoor &door : unlockedDoors) {
        door.giveBack();
    }
    unlockedDoors.clear();
}

/* --- The alarm ------------------------------------------------------------------------------- */

void keepQuiet() {
    constexpr uint32_t clearFrames = 15;
    if (!noVaultAlarm) {
        return;
    }
    /* Each of these counts for one frame. */
    menu::natives::alarmsOff.call();
    menu::natives::angerOff.call();
    menu::natives::crimesIgnore.call(Player::current(), true);
    if (frameNumber() % clearFrames == 0) {
        menu::natives::alarmsClear.call(0);
    }
}

/* --- Safes ----------------------------------------------------------------------------------- */

/* The game's table of the codes: groups of 16 places. */
struct SafeGroup {
    static constexpr int32_t places = 16;

    struct Code {
        uint32_t name;
        uint8_t unknown[0x84];
    };

    int8_t used[places]; /* negative for a free place */
    Code codes[places];
};

static_assert(sizeof(SafeGroup) == 0x890, "a group must match the game");

/* Tells the character all codes, over some frames. */
class SafeCodes {
  public:
    void press() {
        if (isRunning_ || !question_.confirms("This stays in your save. Press again to learn all safe codes.")) {
            return;
        }
        isRunning_ = true;
        next_ = 0;
        learned_ = 0;
    }

    void update() {
        if (!isRunning_) {
            return;
        }
        constexpr int32_t placesPerFrame = 4;
        constexpr uint32_t mostGroups = 0x1000;
        const uintptr_t table = menu::addresses::safeCodes.get();
        const auto groups = memory::read<uint32_t>(table);
        const uintptr_t first = memory::readPointer(table + 8);
        const int32_t places =
            first != 0 && groups <= mostGroups ? static_cast<int32_t>(groups) * SafeGroup::places : 0;
        for (int32_t i = 0; i < placesPerFrame && next_ < places; i++) {
            learn(first, next_++);
        }
        if (next_ >= places) {
            isRunning_ = false;
            showHelp(learned_ > 0 ? "You know all safe codes now." : "There is no safe code left to learn.");
        }
    }

  private:
    void learn(uintptr_t first, int32_t place) {
        const uintptr_t group = first + (static_cast<uintptr_t>(place / SafeGroup::places) * sizeof(SafeGroup));
        const int32_t index = place % SafeGroup::places;
        if (memory::read<int8_t>(group + index) < 0) {
            return;
        }
        const auto code = memory::read<uint32_t>(group + offsetof(SafeGroup, codes) +
                                                 (static_cast<uintptr_t>(index) * sizeof(SafeGroup::Code)));
        const Player player = Player::current();
        if (code == 0 || menu::natives::safeCodeKnown.call<bool>(code, player)) {
            return;
        }
        menu::natives::safeCodeLearn.call(code, player, true, true);
        learned_++;
    }

    SecondPress question_;
    bool isRunning_ = false;
    int32_t next_ = 0;
    int32_t learned_ = 0;
};

SafeCodes safeCodes;

/* --- The page -------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"master_key", masterKey, false},
    {"open_vaults", openVaults, false},
    {"no_vault_alarm", noVaultAlarm, false},
};

constexpr auto lockNeeds =
    listOf<nearbyNeeds, menu::natives::doorLocked, menu::natives::doorSetLocked, menu::addresses::objectMapName,
           menu::addresses::doorNumber, menu::addresses::doorFind, menu::values::doorWish>;

constexpr Item items[] = {
    Toggle("Master key (opens locked doors)", masterKey)
        .needs(needs<lockNeeds>)
        .about("Unlocks doors within 6 m; switching it off locks them again"),
    Section("Banks"),
    Toggle("Open bank vaults", openVaults)
        .icon(icons::moneyBox)
        .needs(needs<lockNeeds, menu::addresses::doorSetOpen>)
        .about("Vaults and other locked doors within 12 m open wide; off closes them again"),
    Toggle("No alarm", noVaultAlarm)
        .icon(icons::cctvOff)
        .needs(needs<menu::natives::alarmsClear, menu::natives::alarmsOff, menu::natives::angerOff,
                     menu::natives::crimesIgnore>)
        .about("Nobody gets scared or angry, and what you do is no crime while this is on"),
    Section("Safes"),
    Action("Learn all safe codes (for good)", [] { safeCodes.press(); })
        .needs(needs<menu::natives::safeCodeKnown, menu::natives::safeCodeLearn, menu::addresses::safeCodes>)
        .about("It stays in your save, so you have to press it twice"),
};

} // namespace

bool isDoor(uintptr_t object) {
    return findDoor(doorIdOf(object)) != 0;
}

const Feature locksFeature = {
    .settings = settings,
    .frame =
        [] {
            updateDoors();
            keepQuiet();
            safeCodes.update();
        },
};

const Page locksPage = {.title = "Doors & safes", .items = items};
