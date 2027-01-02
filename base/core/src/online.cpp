#include "ol/online.hpp"

#include "core/host.hpp"
#include "core/online.hpp"
#include "core/online_box.hpp"
#include "core/voice.hpp"
#include "ol/game.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

online::Status lastStatus;
OnlineBox::TimedView lastView;
OnlineBox::Found lastFound;
uint32_t lastBeat;
uint64_t beatAt;

OnlineBox *box() {
    return ol::host() && ol::host()->shared ? &ol::host()->shared->online : nullptr;
}

/* The loader looks at the network every 10 ms, so its view is a little older than this frame. Now and then it has more
 * to do, and nobody should stand still for that time. */
void bringUpToDate(OnlineBox::TimedView &timed) {
    constexpr float longest = 0.2F; /* seconds */
    constexpr float second = 1'000'000.0F;
    const uint64_t now = clockMicroseconds();
    const float passed = now > timed.time ? static_cast<float>(now - timed.time) / second : 0.0F;
    const float seconds = passed < longest ? passed : longest;
    const auto moveOn = [seconds](xl_vector &place, const xl_vector &velocity) {
        place.x += velocity.x * seconds;
        place.y += velocity.y * seconds;
        place.z += velocity.z * seconds;
    };
    for (online::PlayerNow &player : timed.view.players) {
        moveOn(player.state.position, player.state.velocity);
    }
    for (online::VehicleNow &vehicle : timed.view.vehicles) {
        moveOn(vehicle.state.position, vehicle.state.velocity);
    }
}

void order(const OnlineBox::Order &order) {
    if (box()) {
        box()->orders.put(order);
    }
}

} // namespace

void updateOnline() {
    constexpr uint64_t patience = 3'000'000;
    static OnlineBox::TimedView view; /* too large for the stack of a script */
    static bool isFresh;
    OnlineBox *const from = box();
    if (!from) {
        return;
    }
    const uint64_t now = clockMicroseconds();
    __atomic_store_n(&from->clock, now, __ATOMIC_RELEASE);
    updateVoice();
    const uint32_t beat = __atomic_load_n(&from->beat, __ATOMIC_ACQUIRE);
    if (beat != lastBeat || beatAt == 0) {
        lastBeat = beat;
        beatAt = now;
    }
    online::Status status;
    if (from->status.read(status)) {
        lastStatus = status;
    }
    if (beat == 0 || now - beatAt > patience) {
        lastStatus = {.state = online::State::NoLoader};
    }
    if (lastStatus.state != online::State::Joined) {
        if (isFresh) {
            lastView = {};
            isFresh = false;
        }
        return;
    }
    /* It is written in a moment, so the second attempt works when the first one came too early. */
    if (from->view.read(view) || from->view.read(view)) {
        lastView = view;
        isFresh = true;
        bringUpToDate(lastView);
    }
}

namespace online {

const Status &status() {
    return lastStatus;
}

const View &view() {
    return lastView.view;
}

bool playerInfo(int32_t player, PlayerInfo &out) {
    return box() && player >= 0 && player < XL_MOST_PLAYERS && box()->players[player].read(out);
}

bool vehicleInfo(int32_t place, VehicleInfo &out) {
    return box() && place >= 0 && place < XL_MOST_VEHICLES && box()->vehicles[place].read(out);
}

List<const xl_game> games() {
    static OnlineBox::Found found;
    if (box() && box()->found.read(found)) {
        lastFound = found;
    }
    return {lastFound.games, clamp<int32_t>(lastFound.count, 0, ol::count(lastFound.games))};
}

void host(const HostOptions &options) {
    OnlineBox::Order all = {.act = OnlineBox::Act::Host,
                            .number = static_cast<uint32_t>(options.mostPlayers),
                            .other = options.isPvp ? 1U : 0U,
                            .isForAll = options.isForAll};
    copyText(all.name, options.name);
    copyText(all.password, options.password);
    copyText(all.text, options.game);
    order(all);
}

void join(const xl_address &address, const char *password, const char *name) {
    OnlineBox::Order all = {.act = OnlineBox::Act::Join, .address = address};
    copyText(all.name, name);
    copyText(all.password, password);
    order(all);
}

void leave() {
    order({.act = OnlineBox::Act::Leave});
}

void openWay() {
    order({.act = OnlineBox::Act::Open});
}

void search() {
    order({.act = OnlineBox::Act::Search});
}

void ask(const xl_address &address) {
    order({.act = OnlineBox::Act::Ask, .address = address});
}

bool invite(Invite &out) {
    return box() && box()->invite.read(out) && out.address[0] != '\0';
}

void setPvp(bool on) {
    order({.act = OnlineBox::Act::Pvp, .number = on ? 1U : 0U});
}

void setPracticePlayers(int32_t count) {
    order({.act = OnlineBox::Act::Practice, .number = static_cast<uint32_t>(count)});
}

void kick(int32_t player) {
    order({.act = OnlineBox::Act::Kick, .player = player});
}

void setAdminPassword(const char *password) {
    OnlineBox::Order all = {.act = OnlineBox::Act::Admins};
    copyText(all.password, password);
    order(all);
}

void command(xl_command what, int32_t player, uint32_t number, const char *text) {
    OnlineBox::Order all = {.act = OnlineBox::Act::Command,
                            .player = player < 0 ? int32_t{XL_NOBODY} : player,
                            .number = static_cast<uint32_t>(what),
                            .other = number};
    copyText(all.text, text);
    order(all);
}

void setRule(xl_rule rule, uint16_t value) {
    command(XL_COMMAND_RULE, rule, value);
}

void chat(const char *text) {
    OnlineBox::Order all = {.act = OnlineBox::Act::Chat};
    copyText(all.text, text);
    order(all);
}

void hit(int32_t player, int32_t percent, uint32_t weapon) {
    order({.act = OnlineBox::Act::Hit,
           .player = player,
           .number = static_cast<uint32_t>(clamp<int32_t>(percent, 0, 255)),
           .other = weapon});
}

void animate(const xl_animation &animation) {
    order({.act = OnlineBox::Act::Animate, .animation = animation});
}

void together(const xl_together &what) {
    order({.act = OnlineBox::Act::Together, .player = what.player, .together = what});
}

void togetherForAll(const xl_together &what) {
    order({.act = OnlineBox::Act::Together, .player = XL_NOBODY, .together = what});
}

void setWorld(const xl_world &world) {
    order({.act = OnlineBox::Act::World, .number = world.time, .other = world.weather});
}

void setLook(const xl_look &look) {
    if (box()) {
        box()->look.write(look);
    }
}

void setState(const xl_player_state &state) {
    if (box()) {
        box()->me.write({.time = clockMicroseconds(), .state = state});
    }
}

void shareVehicle(int32_t place, const xl_build &build) {
    static OnlineBox::OwnVehicle next;
    if (!box() || place < 0 || place >= mostVehicles) {
        return;
    }
    Guarded<OnlineBox::OwnVehicle> &own = box()->own[place];
    next = own.value; /* nobody else writes it */
    next.serial += next.version == 0 ? 1 : 0;
    next.version++;
    next.version += next.version == 0 ? 1 : 0;
    next.adopted = next.serial == own.value.serial ? next.adopted : uint16_t{XL_NO_VEHICLE};
    next.build = build;
    own.write(next);
}

void adoptVehicle(int32_t place, uint16_t id) {
    static OnlineBox::OwnVehicle next;
    if (!box() || place < 0 || place >= mostVehicles) {
        return;
    }
    next = {.version = 1, .serial = box()->own[place].value.serial + 1, .adopted = id, .build = {}};
    box()->own[place].write(next);
}

void moveVehicle(int32_t place, const xl_vehicle_state &state) {
    if (box() && place >= 0 && place < mostVehicles) {
        box()->moves[place].write(
            {.time = clockMicroseconds(), .serial = box()->own[place].value.serial, .state = state});
    }
}

void dropVehicle(int32_t place) {
    static OnlineBox::OwnVehicle next;
    if (!box() || place < 0 || place >= mostVehicles || box()->own[place].value.version == 0) {
        return;
    }
    next = {.version = 0, .serial = box()->own[place].value.serial, .adopted = XL_NO_VEHICLE, .build = {}};
    box()->own[place].write(next);
}

void removeVehicle(uint16_t id) {
    order({.act = OnlineBox::Act::Remove, .number = id});
}

uint16_t vehicleId(int32_t place) {
    if (!box() || place < 0 || place >= mostVehicles) {
        return XL_NO_VEHICLE;
    }
    const OnlineBox::OwnVehicle &own = box()->own[place].value;
    if (own.version == 0) {
        return XL_NO_VEHICLE;
    }
    const OnlineBox::Given &given = box()->given[place];
    /* The loader writes the serial last, so it has to be read first. */
    const bool isFresh = __atomic_load_n(&given.serial, __ATOMIC_ACQUIRE) == own.serial;
    return isFresh ? static_cast<uint16_t>(__atomic_load_n(&given.id, __ATOMIC_ACQUIRE)) : own.adopted;
}

bool nextEvent(xl_event &out) {
    return box() && box()->events.take(out);
}

} // namespace online

} // namespace ol
