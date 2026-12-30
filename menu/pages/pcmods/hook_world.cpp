#include "ol/ray.hpp"
#include "pcmods/mod.hpp"

/* What ViceHook has for the world: making things, finding them, weapons, money and rays. */

using namespace ol;

namespace pcMods {

namespace {

constexpr int32_t yes = 1;
constexpr int32_t no = 0;

/* --- Making things -------------------------------------------------------------------------------------- */

/* The mod waits while the menu makes one thing after the other. */
struct Order {
    bool isBusy = false;
    bool isMade = false;
    Entity made;

    void finish(const Entity &entity) {
        made = entity;
        isMade = true;
        isBusy = false;
    }
};

constexpr int32_t mostFrames = 900; /* that a mod waits for one */

/* `ask` returns false for as long as there is another one to make first. */
template <typename Ask> int32_t make(Order &order, Handle *out, const Ask &ask) {
    int32_t frames = 0;
    const auto wait = [&frames] {
        waitInPcMod(0);
        return ++frames < mostFrames;
    };
    if (out) {
        *out = {};
    }
    while (order.isBusy) {
        if (!wait()) {
            return no;
        }
    }
    order = {.isBusy = true};
    bool isAsked = false;
    while (!isAsked) {
        onGameStack([&] { isAsked = ask(); });
        if (!isAsked && !wait()) {
            order.isBusy = false;
            return no;
        }
    }
    while (!order.isMade) {
        if (!wait()) {
            return no;
        }
    }
    const Entity made = order.made;
    order.isMade = false;
    if (made.handle() == Handle{}) {
        return no;
    }
    onGameStack([&made] { caller().made.add(made); });
    if (out) {
        *out = made.handle();
    }
    return yes;
}

/* In radians, from north to the left. */
Vec3 directionOf(float heading) {
    return {.x = -sin(heading), .y = cos(heading)};
}

bool isNumber(const Vec3 &place) {
    constexpr float far = 100'000.0F;
    const auto isFine = [](float value) { return value > -far && value < far; };
    return isFine(place.x) && isFine(place.y) && isFine(place.z);
}

Order vehicleOrder;
Order personOrder;
Order propOrder;

int32_t OL_PC spawnVehicle(uint64_t model, Vec3 place, float heading, Handle *out) {
    bool isKnown = false;
    onGameStack([&] { isKnown = isModelInGame(model); });
    if (!isKnown || !isNumber(place)) {
        return no;
    }
    const VehicleRequest request = {.model = static_cast<VehicleModel>(model),
                                    .position = place,
                                    .forward = directionOf(heading),
                                    .inTheAir = true};
    return make(vehicleOrder, out, [&request] {
        return requestVehicle(request,
                              [](const Vehicle &vehicle, VehicleResult /*result*/) { vehicleOrder.finish(vehicle); });
    });
}

int32_t OL_PC spawnPed(uint64_t model, Vec3 place, float heading, Handle *out) {
    bool isKnown = false;
    onGameStack([&] { isKnown = isModelInGame(model); });
    if (!isKnown || !isNumber(place)) {
        return no;
    }
    const PersonRequest request = {.model = model, .position = place, .forward = directionOf(heading)};
    return make(personOrder, out, [&request] {
        return requestPerson(request, [](const Person &person) { personOrder.finish(person); });
    });
}

int32_t OL_PC spawnPedOutfit(uint64_t model, Vec3 place, float heading, uint32_t /*outfit*/, Handle *out) {
    return spawnPed(model, place, heading, out);
}

int32_t OL_PC spawnObject(uint64_t model, Vec3 place, Handle *out) {
    bool isKnown = false;
    onGameStack([&] { isKnown = isModelInGame(model); });
    if (!isKnown || !isNumber(place)) {
        return no;
    }
    const PropRequest request = {.model = model, .position = place, .forward = directionOf(0.0F)};
    return make(propOrder, out,
                [&request] { return requestProp(request, [](const Entity &prop) { propOrder.finish(prop); }); });
}

/* --- Finding things ---------------------------------------------------------------------------------------- */

struct Found {
    uintptr_t object = 0;
    float distance = 0.0F;
};

constexpr int32_t mostFound = 256;

/* The nearest first. Returns how many there are, also those without room. */
int32_t find(EntityKind kind, const Vec3 &middle, float radius, List<Found> out) {
    int32_t size = 0;
    int32_t used = 0;
    for (const uintptr_t object : EntityList(kind)) {
        const float distance = objectPosition(object).distance(middle);
        if (distance > radius || (kind == EntityKind::Object && isRemoved(object))) {
            continue;
        }
        size++;
        if (used == out.size() && (used == 0 || out[used - 1].distance <= distance)) {
            continue;
        }
        int32_t place = used < out.size() ? used++ : used - 1;
        for (; place > 0 && out[place - 1].distance > distance; place--) {
            out[place] = out[place - 1];
        }
        out[place] = {.object = object, .distance = distance};
    }
    return size;
}

int32_t list(int32_t kind, const Vec3 &middle, float radius, Handle *out, int32_t room) {
    static constexpr EntityKind kinds[] = {EntityKind::Person, EntityKind::Vehicle, EntityKind::Object};
    static Found found[mostFound];
    if (kind < 0 || kind >= count(kinds)) {
        return -1;
    }
    const int32_t used = clamp(out ? room : 0, 0, mostFound);
    const int32_t size = find(kinds[kind], middle, radius, {found, used});
    for (int32_t i = 0; i < used && i < size; i++) {
        out[i] = Entity::of(found[i].object).handle();
    }
    return size;
}

int32_t OL_PC worldGetNear(int32_t kind, const Vec3 *place, float radius, Handle *out, int32_t room) {
    int32_t size = -1;
    if (place && radius > 0.0F) {
        onGameStack([&] { size = list(kind, *place, radius, out, room); });
    }
    return size;
}

/* Those around the player come first, as nobody can ask for more than some hundred. */
int32_t OL_PC worldGetAll(int32_t kind, Handle *out, int32_t room) {
    constexpr float everywhere = 1'000'000.0F;
    int32_t size = -1;
    onGameStack([&] { size = list(kind, Player::current().position(), everywhere, out, room); });
    return size;
}

struct RayHit {
    Vec3 place;
    Vec3 normal;
    Handle entity;
};
static_assert(sizeof(RayHit) == 48, "it must be as mods know it");

int32_t OL_PC raycast(const Vec3 *from, const Vec3 *to, int32_t /*flags*/, Handle ignored, int32_t /*options*/,
                      RayHit *hit) {
    RayEnd end;
    bool isDone = false;
    if (hit) {
        *hit = {};
    }
    if (!from || !to || !isNumber(*from) || !isNumber(*to)) {
        return -1;
    }
    onGameStack([&] { isDone = castRay(*from, *to, RayKind::Everything, Entity(ignored), end); });
    if (isDone && end.hit && hit) {
        /* The game's answer here has no surface with it, so this one faces the start. */
        *hit = {.place = end.position, .normal = (*from - *to).normalized(), .entity = end.entity.handle()};
    }
    return isDone ? (end.hit ? yes : no) : -1;
}

/* --- What people carry ----------------------------------------------------------------------------------------- */

int32_t OL_PC giveWeapon(Handle person, uint32_t weapon) {
    constexpr int32_t patience = 30; /* frames until it is there */
    const Inventory inventory{Entity(person)};
    const auto wanted = static_cast<Weapon>(weapon);
    bool isThere = false;
    onGameStack([&] {
        isThere = inventory.hasWeapon(wanted);
        if (!isThere) {
            inventory.giveWeapon(wanted);
        }
    });
    for (int32_t i = 0; i < patience && !isThere; i++) {
        waitInPcMod(0);
        onGameStack([&] { isThere = inventory.hasWeapon(wanted); });
    }
    return isThere ? yes : no;
}

int32_t OL_PC giveItem(Handle person, uint32_t item, int32_t amount) {
    constexpr int32_t most = 0xffff;
    bool isGiven = false;
    if (amount > 0 && amount <= most) {
        onGameStack([&] { isGiven = Inventory{Entity(person)}.giveItem(static_cast<ItemId>(item), amount); });
    }
    return isGiven ? yes : no;
}

int32_t OL_PC itemCount(Handle person, uint32_t item) {
    int32_t amount = -1;
    onGameStack([&] { amount = Inventory{Entity(person)}.amountOf(static_cast<ItemId>(item)); });
    return amount;
}

/* --- Money ---------------------------------------------------------------------------------------------------------
 */

constexpr int32_t wallet = 0;
constexpr int32_t checking = 2;

int64_t OL_PC moneyGet(int32_t which) {
    int64_t amount = -1;
    if (which == wallet || which == checking) {
        onGameStack([&] { amount = Player::current().money(which == wallet ? Account::Cash : Account::Bank); });
    }
    return amount;
}

int32_t OL_PC moneyAdd(int32_t which, int64_t amount) {
    bool isDone = false;
    if (which == wallet || which == checking) {
        const Account account = which == wallet ? Account::Cash : Account::Bank;
        onGameStack([&] {
            const Player player = Player::current();
            isDone = amount < 0 ? player.takeMoney(-amount, account) : player.addMoney(amount, account);
        });
    }
    return isDone ? yes : no;
}

} // namespace

Functions worldFunctions() {
    static const PcFunction all[] = {
        pcFunction("spawnVehicle", spawnVehicle),
        pcFunction("spawnPed", spawnPed),
        pcFunction("spawnPedOutfit", spawnPedOutfit),
        pcFunction("spawnObject", spawnObject),
        pcFunction("worldGetAll", worldGetAll),
        pcFunction("worldGetNear", worldGetNear),
        pcFunction("raycast", raycast),
        pcFunction("giveWeapon", giveWeapon),
        pcFunction("giveItem", giveItem),
        pcFunction("itemCount", itemCount),
        pcFunction("moneyGet", moneyGet),
        pcFunction("moneyAdd", moneyAdd),
    };
    return all;
}

} // namespace pcMods
