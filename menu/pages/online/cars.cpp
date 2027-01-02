#include "online/cars.hpp"

#include "vehicle/plate.hpp"

using namespace ol;

namespace lan {

Cars cars;

namespace {

/* What the game calls the controls of a vehicle. */
enum class Control : uint32_t {
    Steering = 0x74d5e091,
    Throttle = 0xea0151dc,
    Handbrake = 0x281e61a5,
};

constexpr float reach = 300.0F;    /* metres to the others' vehicles that are here */
constexpr float farthest = 360.0F; /* before they go again */
constexpr int32_t mostMade = 24;
constexpr uint32_t patience = 90; /* frames until it is tried again */

uint16_t beingMade; /* the one that the game makes right now, or XL_NO_VEHICLE */
xl_build toldBuilds[online::mostVehicles];

bool isMine(const online::VehicleNow &now) {
    return now.owner == online::status().me;
}

bool isDriving(const Player &player, const Vehicle &vehicle) {
    return player.vehicle() == vehicle && menu::natives::pedSeat.call<int32_t>(player) == seats::driver;
}

/* --- What the others get to know --- */

void writeBuild(const Vehicle &vehicle, xl_build &out) {
    __builtin_memset(&out, 0, sizeof out);
    out.model = vehicle.model();
    if (areKnown(needs<plateNeeds>)) {
        plate::read(vehicle, out.plate);
    }
    if (areKnown(needs<Vehicle::partNeeds>)) {
        VehiclePart room[mostWornParts];
        for (const VehiclePart &part : vehicle.parts(room)) {
            if (out.count < XL_PARTS) {
                out.parts[out.count++] = part.id;
            }
        }
    }
}

float readControl(const Vehicle &vehicle, Control control, float otherwise) {
    float value = otherwise;
    if (menu::natives::vehicleInput.isKnown()) {
        // NOLINTNEXTLINE(misc-const-correctness): the native writes it
        menu::natives::vehicleInput.call(vehicle, control, &value);
    }
    return value >= -1.0F && value <= 1.0F ? value : 0.0F;
}

bool isNight() {
    constexpr int32_t evening = 20;
    constexpr int32_t morning = 6;
    const int32_t hour = World::time().hour;
    return hour >= evening || hour < morning;
}

bool isHonking() {
    return menu::natives::pedHonking.isKnown() ? (menu::natives::pedHonking.call<uint32_t>(Player::current()) & 1U) != 0
                                               : padInput().isHeld(buttons::l3);
}

uint16_t flagsOf(const Vehicle &vehicle, bool isDriven, float throttle) {
    uint16_t flags = 0;
    const auto add = [&flags](bool isOn, int32_t flag) { flags = static_cast<uint16_t>(flags | (isOn ? flag : 0)); };
    const bool runs = menu::natives::vehicleEngineRuns.isKnown()
                          ? (menu::natives::vehicleEngineRuns.call<uint32_t>(vehicle) & 1U) != 0
                          : isDriven;
    const bool hasSiren = (menu::natives::vehicleSirenOn.call<uint32_t>(vehicle) & 1U) != 0;
    add(runs, XL_ENGINE);
    add(runs && isNight(), XL_LIGHTS);
    add(hasSiren, XL_SIREN);
    add(isDriven && isHonking(), XL_HORN);
    add(isDriven && throttle < 0.0F, XL_BRAKE);
    add(vehicle.health() <= 0, XL_WRECKED);
    return flags;
}

xl_vehicle_state stateOf(const Vehicle &vehicle, const Axes &before, const Axes &now, bool isDriven, uint32_t frames) {
    constexpr int32_t fullHealth = 1000;
    constexpr int32_t whole = 100;
    const float seconds = frameSeconds() * static_cast<float>(frames);
    const float throttle = isDriven ? readControl(vehicle, Control::Throttle, 0.0F) : 0.0F;
    return {
        .position = packed(vehicle.position()),
        .rotation = now.rotation(),
        .velocity = packed(vehicle.velocity()),
        .spin = packed(seconds > 0.0F ? before.turnTo(now) * (1.0F / seconds) : Vec3{}),
        .steering = isDriven ? readControl(vehicle, Control::Steering, 0.0F) : 0.0F,
        .throttle = throttle,
        .flags = flagsOf(vehicle, isDriven, throttle),
        .health = static_cast<uint8_t>(clamp(vehicle.health() * whole / fullHealth, 0, whole)),
    };
}

/* --- What the others did --- */

void showControls(const Vehicle &vehicle, const xl_vehicle_state &state) {
    menu::natives::vehicleSetInput.call(vehicle, Control::Steering, state.steering, 0);
    menu::natives::vehicleSetInput.call(vehicle, Control::Throttle, state.throttle, 0);
    menu::natives::vehicleSetInput.call(vehicle, Control::Handbrake, (state.flags & XL_HANDBRAKE) != 0 ? 1.0F : 0.0F,
                                        0);
}

void showFlags(const Vehicle &vehicle, uint16_t before, uint16_t now) {
    constexpr int32_t lightsOn = 2;
    constexpr int32_t lightsAsUsual = 0;
    constexpr int32_t untilStopped = -1;
    const auto changed = [before, now](int32_t flag) { return ((before ^ now) & flag) != 0; };
    const auto has = [now](int32_t flag) { return (now & flag) != 0; };
    if (changed(XL_ENGINE)) {
        if (has(XL_ENGINE)) {
            vehicle.startEngine();
        } else {
            vehicle.letEngineStop();
        }
    }
    if (changed(XL_LIGHTS) && menu::natives::vehicleSetLights.isKnown()) {
        menu::natives::vehicleSetLights.call(vehicle, has(XL_LIGHTS) ? lightsOn : lightsAsUsual);
    }
    if (changed(XL_SIREN) && menu::natives::vehicleSiren.isKnown()) {
        menu::natives::vehicleSiren.call(vehicle, has(XL_SIREN));
    }
    if (changed(XL_HORN) && areKnown(needs<menu::natives::vehicleHonk, menu::natives::vehicleStopHonking>)) {
        if (has(XL_HORN)) {
            menu::natives::vehicleHonk.call(vehicle, untilStopped);
        } else {
            menu::natives::vehicleStopHonking.call(vehicle);
        }
    }
    if ((changed(XL_LEFT_BLINKER) || changed(XL_RIGHT_BLINKER)) && menu::natives::vehicleIndicator.isKnown()) {
        menu::natives::vehicleIndicator.call(vehicle, 0, has(XL_LEFT_BLINKER), 0);
        menu::natives::vehicleIndicator.call(vehicle, 1, has(XL_RIGHT_BLINKER), 0);
    }
}

} // namespace

/* --- Who has which one --- */

/* Those of this game stay in it. Only the ones that this menu made go, and not with the player in them. */
void Cars::letGo(const Vehicle &vehicle, bool isMade) {
    if (!vehicle || !isMade) {
        return;
    }
    if (Player::current().vehicle() == vehicle) {
        kept_ = vehicle;
    } else {
        vehicle.remove();
    }
}

int32_t Cars::placeOf(uint16_t id) const {
    for (int32_t i = 0; i < count(own_); i++) {
        if (own_[i].vehicle.handle() && online::vehicleId(i) == id) {
            return i;
        }
    }
    return -1;
}

int32_t Cars::placeOf(const Vehicle &vehicle) const {
    for (int32_t i = 0; i < count(own_); i++) {
        if (own_[i].vehicle.handle() && own_[i].vehicle == vehicle) {
            return i;
        }
    }
    return -1;
}

int32_t Cars::freePlace() const {
    for (int32_t i = 0; i < count(own_); i++) {
        if (!own_[i].vehicle.handle()) {
            return i;
        }
    }
    return -1;
}

int32_t Cars::oldestPlace(const Vehicle &except) const {
    int32_t oldest = -1;
    for (int32_t i = 0; i < count(own_); i++) {
        const bool isOlder = oldest < 0 || tickNumber() - own_[i].usedAt > tickNumber() - own_[oldest].usedAt;
        if (own_[i].vehicle != except && isOlder) {
            oldest = i;
        }
    }
    return oldest;
}

Vehicle Cars::find(uint16_t id) const {
    if (id == XL_NO_VEHICLE) {
        return {};
    }
    for (const Other &other : others_) {
        if (other.id == id && other.vehicle) {
            return other.vehicle;
        }
    }
    const int32_t place = placeOf(id);
    return place >= 0 ? own_[place].vehicle : Vehicle();
}

uint16_t Cars::idOf(const Vehicle &vehicle) const {
    if (!vehicle.handle()) {
        return XL_NO_VEHICLE;
    }
    for (const Other &other : others_) {
        if (other.vehicle == vehicle) {
            return other.id;
        }
    }
    const int32_t place = placeOf(vehicle);
    return place >= 0 ? online::vehicleId(place) : uint16_t{XL_NO_VEHICLE};
}

bool Cars::isOthers(const Vehicle &vehicle) const {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Other &other : others_) {
        if (vehicle.handle() && other.vehicle == vehicle) {
            return true;
        }
    }
    return false;
}

void Cars::drop(int32_t place) {
    letGo(own_[place].vehicle, own_[place].isMade);
    handOver(place);
}

/* It stays where it is. */
void Cars::handOver(int32_t place) {
    online::dropVehicle(place);
    own_[place] = {};
}

/* As it was before somebody else moved it. */
void Cars::giveBack(Other &other) {
    other.vehicle.setInvincible(false);
    showFlags(other.vehicle, other.flags, 0);
    if (other.hasInputs) {
        menu::natives::vehicleOwnInputs.call(other.vehicle, false);
    }
    other.flags = 0;
    other.hasInputs = false;
}

/* Nobody else moves it any more. */
void Cars::release(Other &other) {
    if (other.vehicle) {
        giveBack(other);
        letGo(other.vehicle, other.isMade);
    }
    other.vehicle = {};
    other.isMade = false;
}

/* Lets those go that are not in the game any more. */
void Cars::followList() {
    const online::View &view = online::view();
    for (int32_t i = 0; i < count(others_); i++) {
        Other &other = others_[i];
        const online::VehicleNow &now = view.vehicles[i];
        if (other.id != now.id) {
            release(other); /* the player keeps the one they sit in, and shares it again */
            other = {.id = now.id};
        }
        if (other.id != XL_NO_VEHICLE) {
            followOwner(other, now);
        }
    }
}

/* Whoever drives it gets it, and somebody else when its owner leaves. */
void Cars::followOwner(Other &other, const online::VehicleNow &now) {
    const int32_t place = placeOf(now.id);
    if (!isMine(now)) {
        if (place >= 0) {
            other.vehicle = own_[place].vehicle;
            other.isMade = own_[place].isMade;
            other.flags = 0;
            other.vehicle.setInvincible(true);
            handOver(place);
        }
        return;
    }
    if (place >= 0) {
        return;
    }
    if (!other.vehicle) {
        /* Nobody could see it drive, as it is not here. */
        if (tickNumber() - other.waitsFrom > patience) {
            other.waitsFrom = tickNumber();
            online::removeVehicle(now.id);
        }
        return;
    }
    int32_t free = freePlace();
    if (free < 0) {
        free = oldestPlace(Player::current().vehicle());
        drop(free);
    }
    giveBack(other);
    own_[free] = {
        .vehicle = other.vehicle, .axes = Axes::of(other.vehicle), .usedAt = tickNumber(), .isMade = other.isMade};
    online::adoptVehicle(free, now.id);
    other.vehicle = {};
    other.isMade = false;
}

/* --- Those of this player --- */

void Cars::shareDriven(const Player &player) {
    const Vehicle vehicle = player.vehicle();
    if (!vehicle || isOthers(vehicle)) {
        return;
    }
    int32_t place = placeOf(vehicle);
    if (place >= 0) {
        own_[place].usedAt = tickNumber();
        return;
    }
    place = freePlace();
    if (place < 0) {
        place = oldestPlace(vehicle);
        drop(place);
    }
    writeBuild(vehicle, toldBuilds[place]);
    own_[place] = {.vehicle = vehicle,
                   .axes = Axes::of(vehicle),
                   .usedAt = tickNumber(),
                   .isMade = kept_.handle() && kept_ == vehicle,
                   .isTold = true};
    online::shareVehicle(place, toldBuilds[place]);
}

void Cars::tellOwn(const Player &player) {
    constexpr uint32_t betweenBuilds = 90;
    constexpr uint32_t betweenLooks = 6; /* frames, for one that stands around */
    constexpr float standing = 0.05F;    /* metres per second */
    constexpr float tooFar = 600.0F;
    static xl_build build; /* too large for the stack of a script */
    for (int32_t i = 0; i < count(own_); i++) {
        Own &own = own_[i];
        if (!own.vehicle.handle()) {
            continue;
        }
        const bool isUsed = player.vehicle() == own.vehicle;
        if (own.isParked && !isUsed && tickNumber() - own.toldAt < betweenLooks) {
            continue;
        }
        if (!own.vehicle || (!isUsed && own.vehicle.distanceTo(player) > tooFar)) {
            drop(i);
            continue;
        }
        const Axes axes = Axes::of(own.vehicle);
        const uint32_t passed = own.toldAt != 0 ? tickNumber() - own.toldAt : 1;
        online::moveVehicle(i, stateOf(own.vehicle, own.axes, axes, isDriving(player, own.vehicle), passed));
        own.axes = axes;
        own.toldAt = tickNumber();
        own.isParked = !isUsed && own.vehicle.velocity().length() < standing;
        if (isUsed && isTick(betweenBuilds)) {
            writeBuild(own.vehicle, build);
            if (!own.isTold || !sameBytes(&build, &toldBuilds[i], sizeof build)) {
                own.isTold = true;
                toldBuilds[i] = build;
                online::shareVehicle(i, build);
            }
        }
    }
}

/* --- Those of the others --- */

void Cars::made(const Vehicle &vehicle, VehicleResult result) {
    const uint16_t id = beingMade;
    beingMade = XL_NO_VEHICLE;
    for (int32_t i = 0; i < count(cars.others_); i++) {
        Other &other = cars.others_[i];
        if (other.id != id || id == XL_NO_VEHICLE) {
            continue;
        }
        other.waitsFrom = tickNumber();
        if (result == VehicleResult::Made) {
            other.vehicle = vehicle;
            other.isMade = true;
            other.build = 0;
            other.flags = 0;
            other.isWrecked = false;
            vehicle.setInvincible(true);
        }
        return;
    }
    vehicle.remove(); /* it left in the meantime */
}

void Cars::makeNearest(const Player &player) {
    static online::VehicleInfo info;
    const online::View &view = online::view();
    const Vec3 here = player.position();
    int32_t nearest = -1;
    int32_t madeCount = 0;
    float distance = reach;
    for (int32_t i = 0; i < count(others_); i++) {
        const Other &other = others_[i];
        const online::VehicleNow &now = view.vehicles[i];
        madeCount += other.vehicle ? 1 : 0;
        if (other.id == XL_NO_VEHICLE || other.vehicle || isMine(now) || !now.hasState ||
            (now.state.flags & XL_WRECKED) != 0 ||
            (other.waitsFrom != 0 && tickNumber() - other.waitsFrom < patience)) {
            continue;
        }
        const float away = vectorOf(now.state.position).distance(here);
        if (away < distance) {
            distance = away;
            nearest = i;
        }
    }
    if (nearest < 0 || madeCount >= mostMade || beingMade != XL_NO_VEHICLE || !online::vehicleInfo(nearest, info)) {
        return;
    }
    const xl_vehicle_state &state = view.vehicles[nearest].state;
    /* Somebody with other files or another version of the game may have one that is not here, and anything may come
     * through a network. */
    const auto wanted = static_cast<VehicleModel>(info.build.model);
    const VehicleModel model = infoOf(wanted) && isModelInGame(info.build.model) ? wanted : VehicleModel::Akane;
    beingMade = others_[nearest].id;
    const bool isStarted = requestVehicle({.model = model,
                                           .position = vectorOf(state.position),
                                           .forward = Axes::of(state.rotation).forward.horizontal().normalized(),
                                           .inTheAir = true},
                                          made);
    if (!isStarted) {
        beingMade = XL_NO_VEHICLE;
    }
}

void Cars::dress(Other &other, int32_t place) {
    static online::VehicleInfo info;
    const uint32_t build = online::view().vehicles[place].info;
    if (other.build == build || !online::vehicleInfo(place, info)) {
        return;
    }
    other.build = build;
    if (other.vehicle.model() != info.build.model) {
        return; /* only a stand-in, which cannot wear these */
    }
    if (info.build.count > 0 && areKnown(needs<Vehicle::partNeeds>)) {
        VehiclePart room[mostWornParts];
        int32_t used = 0;
        for (int32_t i = 0; i < info.build.count && i < XL_PARTS && used < count(room); i++) {
            if (const VehiclePart part = partOf(info.build.parts[i])) {
                room[used++] = part;
            }
        }
        other.vehicle.wear({room, used});
    }
    if (info.build.plate[0] != '\0' && areKnown(needs<plateNeeds>)) {
        plate::write(other.vehicle, info.build.plate);
    }
}

void Cars::move(Other &other, const online::VehicleNow &now, const Player &player) {
    constexpr float closeBy = 0.12F;  /* metres */
    constexpr float tooFar = 6.0F;    /* then it is put there */
    constexpr float halfLost = 0.5F;  /* the cosine of 60 degrees */
    constexpr float asGood = 0.9995F; /* of less than 2 degrees */
    constexpr float standing = 0.05F; /* metres per second */
    constexpr float gain = 6.0F;      /* of the way that is left, in a second */
    constexpr float quick = 25.0F;    /* the same of its speed, which would jump with every packet */
    constexpr float fastest = 12.0F;  /* radians per second */
    constexpr float blast = 15.0F;    /* metres */
    const xl_vehicle_state &state = now.state;
    const Vehicle &vehicle = other.vehicle;
    const Vec3 way = vectorOf(state.position) - vehicle.position();
    const Vec3 velocity = vectorOf(state.velocity);
    const Axes wanted = Axes::of(state.rotation);
    const Axes axes = Axes::of(vehicle);
    const float likeness = axes.likeness(wanted);

    const bool isWrecked = (state.flags & XL_WRECKED) != 0;
    const bool isHarmless = online::status().isPvp || vehicle.distanceTo(player) > blast;
    if (isWrecked && !other.isWrecked && isHarmless) {
        other.isWrecked = true;
        vehicle.setInvincible(false);
        vehicle.explode();
    }
    showFlags(vehicle, other.flags, isWrecked ? uint16_t{0} : state.flags);
    other.flags = isWrecked ? uint16_t{0} : state.flags;

    const bool isDriven = !isDriving(player, vehicle) && !vehicle.isSeatFree(seats::driver);
    if (areKnown(needs<menu::natives::vehicleOwnInputs, menu::natives::vehicleSetInput>)) {
        if (isDriven != other.hasInputs) {
            menu::natives::vehicleOwnInputs.call(vehicle, isDriven);
            other.hasInputs = isDriven;
        }
        if (isDriven) {
            showControls(vehicle, state);
        }
    }
    if (way.length() > tooFar || likeness < halfLost) {
        vehicle.setPosition(vectorOf(state.position));
        turnAtOnce(vehicle, wanted);
        vehicle.setVelocity(velocity);
        return;
    }
    const bool isStanding = velocity.length() < standing && vectorOf(state.spin).length() < standing;
    if (isStanding && way.length() < closeBy && likeness > asGood) {
        constexpr uint32_t rest = 8; /* frames */
        other.restsUntil = tickNumber() + rest + (now.id % rest);
        return; /* it rests on its wheels */
    }
    Vec3 spin = vectorOf(state.spin) + (axes.turnTo(wanted) * gain);
    if (spin.length() > fastest) {
        spin = spin.normalized() * fastest;
    }
    const Vec3 before = vehicle.velocity();
    vehicle.setVelocity(before + ((velocity + (way * gain) - before) * clamp(frameSeconds() * quick, 0.0F, 1.0F)));
    natives::entitySpin.call(vehicle, spin);
}

/* Most of them are parked somewhere, and then there is nothing to do for some frames. */
bool Cars::isResting(const Other &other, const online::VehicleNow &now) {
    constexpr float standing = 0.05F; /* metres per second */
    return tickNumber() < other.restsUntil && now.state.flags == other.flags &&
           vectorOf(now.state.velocity).length() < standing;
}

void Cars::update(const Player &player) {
    followList();
    shareDriven(player);
    tellOwn(player);
    makeNearest(player);
    const online::View &view = online::view();
    for (int32_t i = 0; i < count(others_); i++) {
        Other &other = others_[i];
        if (!other.vehicle.handle()) {
            continue;
        }
        const online::VehicleNow &now = view.vehicles[i];
        const bool isMended = other.isWrecked && now.hasState && (now.state.flags & XL_WRECKED) == 0;
        if (!other.vehicle) { /* the game took it away */
            release(other);
            other.waitsFrom = tickNumber();
        } else if (isMended && player.vehicle() != other.vehicle) { /* a wreck stays one, so there is a new one */
            release(other);
            other.isWrecked = false;
            other.waitsFrom = tickNumber();
        } else if (now.hasState && player.vehicle() != other.vehicle &&
                   vectorOf(now.state.position).distance(player.position()) > farthest) {
            release(other);
        } else if (now.hasState && !isResting(other, now)) {
            dress(other, i);
            move(other, now, player);
        }
    }
}

void Cars::stop() {
    for (Other &other : others_) {
        release(other);
    }
    for (int32_t i = 0; i < count(own_); i++) {
        if (own_[i].vehicle.handle()) {
            drop(i);
        }
    }
    forget();
}

void Cars::forget() {
    for (int32_t i = 0; i < count(own_); i++) {
        if (own_[i].vehicle.handle()) {
            handOver(i);
        }
    }
    for (Other &other : others_) {
        other = {};
    }
    beingMade = XL_NO_VEHICLE;
}

} // namespace lan
