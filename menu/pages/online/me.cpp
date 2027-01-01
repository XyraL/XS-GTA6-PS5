#include "online/me.hpp"

#include "online/boarding.hpp"
#include "online/cars.hpp"
#include "online/chat.hpp"
#include "online/players.hpp"
#include "online/rules.hpp"
#include "self/self.hpp"
#include "weapon/carried.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace lan {

namespace {

constexpr int32_t whole = 100; /* percent */

xl_player_state state; /* the last one, with the numbers that go up */

/* Whether the game says so, in a version where it can be asked. */
bool tells(NativeId native, const Player &player) {
    return native.isKnown() && (native.call<uint32_t>(player) & 1U) != 0;
}

Weapon heldWeapon(const Player &player) {
    return areKnown(needs<Inventory::weaponNeeds>) ? player.inventory().currentWeapon() : Weapon::None;
}

bool isAiming(const Player &player, Weapon weapon) {
    if (!isGun(weapon)) {
        return false;
    }
    return menu::natives::pedAiming.isKnown() ? tells(menu::natives::pedAiming, player)
                                              : padInput().isHeld(buttons::l2) && !player.vehicle();
}

/* Where the shots of this player go. */
Vec3 aimPoint() {
    constexpr float reach = 150.0F; /* metres */
    constexpr float usual = 40.0F;
    RayEnd end;
    if (areKnown(needs<cameraRayNeeds>) && cameraRay(reach, end) && end.hit) {
        return end.position;
    }
    return cameraPosition() + (cameraForward() * usual);
}

uint16_t flagsOf(const Player &player, Weapon weapon, bool isShooting) {
    constexpr int32_t beforeOpening = 0;
    constexpr int32_t open = 2;
    uint16_t flags = 0;
    const auto add = [&flags](bool isOn, int32_t flag) { flags = static_cast<uint16_t>(flags | (isOn ? flag : 0)); };
    const bool isOnFoot = !player.vehicle();
    add(!player.isAlive(), XL_DEAD);
    add(isAiming(player, weapon), XL_AIMING);
    add(isShooting, XL_SHOOTING);
    add(isOnFoot && tells(menu::natives::pedDucking, player), XL_CROUCHING);
    add(isOnFoot && tells(menu::natives::pedSwimming, player), XL_SWIMMING);
    add(isOnFoot && (tells(menu::natives::pedFalling, player) || tells(menu::natives::pedIsDown, player)), XL_FALLING);
    add(isOnFoot && tells(menu::natives::pedClimbing, player), XL_CLIMBING);
    add(tells(menu::natives::pedReloading, player), XL_RELOADING);
    if (isOnFoot && menu::natives::pedParachuteState.isKnown()) {
        const auto parachute = menu::natives::pedParachuteState.call<int32_t>(player);
        add(parachute >= beforeOpening && parachute <= open, XL_PARACHUTE);
    }
    return flags;
}

uint8_t healthOf(const Player &player) {
    const int32_t most = player.maxHealth();
    const int32_t health = player.health();
    if (most <= 0 || health <= 0) {
        return 0;
    }
    return static_cast<uint8_t>(clamp(health * whole / most, 1, whole));
}

} // namespace

void tellState(const Player &player) {
    static bool wasJumping;
    const Vehicle vehicle = player.vehicle();
    const Vec3 forward = player.forward();
    const Weapon weapon = heldWeapon(player);
    const bool isShooting = menu::natives::pedShooting.isKnown() && isPlayerShooting();
    const bool isJumping = menu::natives::pedJumping.isKnown() && menu::natives::pedJumping.call<bool>(player);

    state.position = packed(player.position());
    state.velocity = packed(vehicle ? vehicle.velocity() : player.velocity());
    state.heading = headingOf(forward.x, forward.y);
    state.weapon = static_cast<uint32_t>(weapon);
    state.flags = flagsOf(player, weapon, isShooting);
    state.vehicle = cars.idOf(vehicle);
    state.seat = static_cast<int8_t>(
        state.vehicle != XL_NO_VEHICLE ? clamp<int32_t>(menu::natives::pedSeat.call<int32_t>(player), -1, 100) : 0);
    state.health = healthOf(player);
    state.armour = 0; /* the game does not tell it in a way that is known */
    state.shots = static_cast<uint8_t>(state.shots + (isShooting ? 1 : 0));
    state.jumps = static_cast<uint8_t>(state.jumps + (isJumping && !wasJumping ? 1 : 0));
    wasJumping = isJumping;
    if ((state.flags & (XL_AIMING | XL_SHOOTING)) != 0) {
        state.aim = packed(aimPoint());
    }
    online::setState(state);
}

void tellAway() {
    state.flags = XL_HIDDEN | XL_PAUSED;
    state.velocity = {};
    state.vehicle = XL_NO_VEHICLE;
    online::setState(state);
}

void takeHit(const Player &player, int32_t percent) {
    if (!online::status().isPvp || isPlayerProtected() || !player.isAlive()) {
        return;
    }
    const int32_t most = player.maxHealth();
    const int32_t damage = clamp(most * percent / whole, 1, most > 0 ? most : 1);
    const int32_t left = player.health() - damage;
    if (left > 0) {
        player.setHealth(left);
    } else {
        player.kill();
    }
}

/* --- For admins --- */

namespace {

bool isHeld;
EntitySwitch holdSwitch(isHeld, [](const Entity &entity, bool on) { entity.setFrozen(on); });

/* Those who come at once do not end up inside each other. */
void comeTo(const xl_vector &place) {
    constexpr float around = 2.5F; /* metres */
    constexpr float places = 8.0F;
    const float angle = static_cast<float>(online::status().me) * (360.0F / places) * degree;
    Player::teleport(vectorOf(place) + Vec3{.x = cos(angle) * around, .y = sin(angle) * around, .z = 1.0F});
}

} // namespace

void followOrder(const Player &player, const xl_event &event) {
    switch (event.number) {
    case XL_ORDER_GO:
        if (areKnown(needs<Player::teleportNeeds>)) {
            comeTo(event.place);
        }
        break;
    case XL_ORDER_FREEZE:
        if (isHeld != (event.other != 0)) {
            isHeld = event.other != 0;
            addLine("", 0, isHeld ? "An admin holds you here." : "You can move again.");
        }
        break;
    case XL_ORDER_HEAL:
        if (player.isAlive() && areKnown(needs<Person::healthNeeds>)) {
            player.heal();
        }
        break;
    case XL_ORDER_ANNOUNCE:
        announce(event.text);
        break;
    default:
        break;
    }
}

void stayHeld(const Player &player) {
    if (natives::entityFreeze.isKnown()) {
        const Vehicle vehicle = player.vehicle();
        holdSwitch.update(vehicle ? Entity(vehicle) : Entity(player));
    }
}

void letGo() {
    isHeld = false;
    stayHeld(Player::current());
}

void clearSeat(const Player &player) {
    const Vehicle vehicle = player.vehicle();
    const uint16_t id = cars.idOf(vehicle);
    if (id == XL_NO_VEHICLE || !isTick(10)) {
        return;
    }
    const online::View &view = online::view();
    const int32_t me = online::status().me;
    const auto seat = menu::natives::pedSeat.call<int32_t>(player);
    int32_t owner = XL_NOBODY;
    for (const online::VehicleNow &now : view.vehicles) {
        owner = now.id == id ? now.owner : owner;
    }
    for (int32_t i = 0; i < count(view.players); i++) {
        const online::PlayerNow &now = view.players[i];
        const bool isSame = now.hasState && now.state.vehicle == id && now.state.seat == seat;
        if (!isSame || owner == me || (owner != i && i > me)) {
            continue;
        }
        for (int32_t other = seats::passenger; other < vehicle.insideSeatCount() - 1; other++) {
            if (vehicle.isSeatFree(other)) {
                player.enter(vehicle, other);
                return;
            }
        }
        constexpr float beside = 2.5F;
        player.stop();
        player.setPosition(vehicle.position() - (vehicle.right() * beside));
        return;
    }
}

void goTo(int32_t player) {
    constexpr float beside = 2.0F; /* metres */
    const online::PlayerNow &now = online::view().players[player];
    if (!now.hasState) {
        showHelp("It is not known where they are.");
        return;
    }
    const Vec3 side = {.x = cos(now.state.heading) * beside, .y = sin(now.state.heading) * beside, .z = 1.0F};
    Player::teleport(vectorOf(now.state.position) + side);
}

void rideWith(int32_t player) {
    const online::PlayerNow &now = online::view().players[player];
    const Vehicle vehicle = now.hasState ? cars.find(now.state.vehicle) : Vehicle();
    if (!vehicle) {
        if (now.hasState && now.state.vehicle != XL_NO_VEHICLE) {
            showHelp("You are too far away. Go to them first.");
        } else {
            showHelp("They are not in a vehicle.");
        }
        return;
    }
    const int32_t seat = freeSeat(vehicle, now.state.vehicle);
    if (seat == seats::driver) {
        showHelp("All seats are taken.");
    } else {
        Player::current().enter(vehicle, seat);
    }
}

/* --- Time and weather --- */

namespace {

constexpr uint32_t hourSeconds = 3600;
constexpr uint32_t minuteSeconds = 60;

uint32_t seenWorld;      /* the number of the last change that was made here too */
uint32_t appliedWeather; /* or 0 */

xl_world ownWorld() {
    const TimeOfDay time = World::time();
    xl_world world = {.time = (static_cast<uint32_t>(time.hour) * hourSeconds) +
                              (static_cast<uint32_t>(time.minute) * minuteSeconds),
                      .weather = 0};
    if (menu::natives::weatherState.isKnown()) {
        // NOLINTBEGIN(misc-const-correctness): the native writes them
        uint32_t before = 0;
        uint32_t next = 0;
        float share = 0.0F;
        // NOLINTEND(misc-const-correctness)
        menu::natives::weatherState.call(&before, &next, &share);
        world.weather = next;
    }
    return world;
}

void tellWorld() {
    constexpr uint32_t between = 300; /* frames */
    constexpr uint32_t soonest = 30;
    static xl_world told;
    if (!isTick(soonest)) {
        return;
    }
    const xl_world world = ownWorld();
    const uint32_t passed = world.time - told.time;
    constexpr uint32_t jump = 15 * minuteSeconds;
    if (isTick(between) || world.weather != told.weather || passed > jump) {
        told = world;
        online::setWorld(world);
    }
}

bool isWeather(uint32_t key) {
    static constexpr Weather all[] = {
        Weather::Sunny,   Weather::Clear,        Weather::Clouds,    Weather::Overcast,  Weather::DarkOvercast,
        Weather::Misty,   Weather::Fog,          Weather::Drizzle,   Weather::Shower,    Weather::Rain,
        Weather::Thunder, Weather::Thunderstorm, Weather::Hurricane, Weather::Sandstorm,
    };
    for (const Weather weather : all) {
        if (static_cast<uint32_t>(weather) == key) {
            return true;
        }
    }
    return false;
}

void followWorld(const online::Status &status) {
    constexpr int32_t daySeconds = 24 * hourSeconds;
    constexpr int32_t closeEnough = 4 * minuteSeconds;
    if (status.worldNumber == 0 || status.worldNumber == seenWorld) {
        return;
    }
    seenWorld = status.worldNumber;
    const int32_t wanted = static_cast<int32_t>(status.world.time) % daySeconds;
    const int32_t ahead = (static_cast<int32_t>(ownWorld().time) - wanted + daySeconds) % daySeconds;
    if (ahead > closeEnough && ahead < daySeconds - closeEnough && areKnown(needs<World::timeNeeds>)) {
        World::setTime({.hour = wanted / static_cast<int32_t>(hourSeconds),
                        .minute = (wanted / static_cast<int32_t>(minuteSeconds)) % 60});
    }
    if (isWeather(status.world.weather) && status.world.weather != appliedWeather &&
        areKnown(needs<World::weatherNeeds>)) {
        appliedWeather = status.world.weather;
        World::setWeather(static_cast<Weather>(appliedWeather));
    }
}

} // namespace

void shareWorld(bool isOn) {
    const online::Status &status = online::status();
    if (!hasHostTime() && status.leader == status.me) {
        keepOwnWorld();
        tellWorld();
    } else if (isOn || hasHostTime()) {
        followWorld(status);
    } else {
        keepOwnWorld();
    }
}

void keepOwnWorld() {
    if (appliedWeather != 0) {
        World::resetWeather();
    }
    appliedWeather = 0;
    seenWorld = 0;
}

} // namespace lan
