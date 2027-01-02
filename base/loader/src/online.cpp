#include "ol_loader/online.hpp"

#include <algorithm>
#include <cstring>
#include <unistd.h>
#include <utility>

#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

/* The host plays too, and its packets never leave the console. */
constexpr xl_address hostAddress = {{0, 76, 0, 1}, 1};
constexpr xl_address ownAddress = {{0, 76, 0, 2}, 2};

constexpr uint64_t millisecond = 1000; /* in microseconds */

bool isSame(const xl_address &a, const xl_address &b) {
    return std::memcmp(a.ip, b.ip, sizeof a.ip) == 0 && a.port == b.port;
}

/* Nobody else may use the addresses that stand for somebody on this console. */
bool isPretended(const xl_address &address) {
    return address.ip[0] == 0;
}

/* The core ends its texts, but it is another program. */
template <size_t size> std::string textOf(const char (&text)[size]) {
    return {text, strnlen(text, size)};
}

online::State stateOf(xl_status status) {
    switch (status) {
    case XL_JOINING:
        return online::State::Joining;
    case XL_JOINED:
        return online::State::Joined;
    default:
        return online::State::Offline;
    }
}

} // namespace

Online::Online(const Process &process, uint64_t box, std::string menu, uint16_t port, const online::Invite &invite,
               const xl_router_places *places)
    : box_(reinterpret_cast<OnlineBox *>(process.findShared(box, sizeof(OnlineBox)))),
      voice_(process, box_ ? &box_->voice : nullptr), menu_(std::move(menu)), port_(port),
      places_(places ? std::make_unique<xl_router_places>(*places) : nullptr) {
    if (!box_) {
        log("online: the memory is not shared, so there is no playing with others");
    } else if (invite.address[0] != '\0') {
        log("online: this file came with a game to join");
        box_->invite.write(invite);
    }
}

Online::~Online() {
    leave();
    xl_socket_close(&searcher_);
    for (int i = 0; i < 100 && router_->state == XL_ROUTER_CLOSING; i++) { /* the router should not keep it open */
        xl_router_update(router_.get(), xl_clock());
        usleep(10'000);
    }
    xl_router_stop(router_.get());
}

void Online::poll(uint64_t now) {
    if (!box_) {
        return;
    }
    now_ = now;
    followClock();
    OnlineBox::Order order;
    for (int i = 0; i < 32 && box_->orders.take(order); i++) {
        obey(order);
    }
    receive();
    if (client_->status == XL_JOINED) {
        tellMe();
        tellLook();
        tellVehicles();
    }
    xl_client_update(client_.get(), now_);
    if (hosted_) {
        xl_server_update(&hosted_->server, now_);
        xl_bots_update(&hosted_->bots, now_);
        if (client_->status == XL_JOINED && client_->level != XL_OWNER) {
            xl_server_set_level(&hosted_->server, client_->me, XL_OWNER);
        }
    }
    if (client_->status == XL_OFFLINE && socket_.is_open) {
        log("online: over, ", xl_reason_text(client_->reason));
        endings_++;
        close();
    }
    search();
    followRouter();
    showStatus();
    showView();
    voice_.poll(now_, *client_, view_->view, ridden_);
    __atomic_store_n(&box_->beat, std::max(box_->beat + 1, 1U), __ATOMIC_RELEASE);
}

/* The clock of the core says when a frame was, which is always a little before it is read. So the largest difference of
 * the last seconds is the right one. */
void Online::followClock() {
    constexpr int64_t largestStep = 1'000'000;
    constexpr uint64_t window = 2000; /* milliseconds */
    const uint64_t clock = __atomic_load_n(&box_->clock, __ATOMIC_ACQUIRE);
    if (clock == coreClock_) {
        return;
    }
    const auto ahead = static_cast<int64_t>(clock) - static_cast<int64_t>(now_ * millisecond);
    nextAhead_ = std::max(nextAhead_, ahead);
    if (coreClock_ == 0 || ahead > coreAhead_ || coreAhead_ - ahead > largestStep) {
        coreAhead_ = ahead;
    }
    if (now_ - aheadSince_ > window) {
        coreAhead_ = nextAhead_;
        nextAhead_ = ahead;
        aheadSince_ = now_;
    }
    coreClock_ = clock;
    coreClockAt_ = now_;
}

void Online::obey(const OnlineBox::Order &order) {
    using Act = OnlineBox::Act;
    const auto player = static_cast<uint8_t>(order.player);
    switch (order.act) {
    case Act::Host:
        host(order);
        break;
    case Act::Join:
        join(order.address, order);
        break;
    case Act::Leave:
        leave();
        break;
    case Act::Search:
        startSearch();
        break;
    case Act::Pvp:
        if (hosted_) {
            xl_server_set_pvp(&hosted_->server, order.number != 0 ? 1 : 0);
        }
        break;
    case Act::Practice:
        if (hosted_) {
            xl_bots_set_count(&hosted_->bots, static_cast<int>(std::min(order.number, uint32_t{XL_MOST_BOTS})));
        }
        break;
    case Act::Kick:
        if (hosted_ && player != client_->me) {
            xl_server_kick(&hosted_->server, player);
        }
        break;
    case Act::Chat:
        xl_client_chat(client_.get(), textOf(order.text).c_str());
        break;
    case Act::Hit:
        xl_client_hit(client_.get(), player, order.number, order.other);
        break;
    case Act::Animate:
        xl_client_animate(client_.get(), &order.animation);
        break;
    case Act::World: {
        const xl_world world = {.time = order.number, .weather = order.other};
        xl_client_set_world(client_.get(), &world);
        break;
    }
    case Act::Remove:
        xl_client_remove_vehicle(client_.get(), static_cast<uint16_t>(order.number));
        break;
    case Act::Ask:
        if (constexpr size_t most = 8; nextAsked_.size() < most && !isPretended(order.address)) {
            nextAsked_.push_back(order.address);
        }
        break;
    case Act::Open:
        openWay();
        break;
    case Act::Admins:
        if (hosted_) {
            xl_server_set_admin_password(&hosted_->server, textOf(order.password).c_str());
        }
        break;
    case Act::Command:
        xl_client_command(client_.get(), static_cast<xl_command>(order.number), player, order.other,
                          textOf(order.text).c_str());
        break;
    case Act::Together: {
        std::array<uint8_t, XL_TOGETHER_SIZE> bytes;
        xl_write_together(&order.together, bytes.data());
        xl_client_custom(client_.get(), player, XL_TOGETHER, bytes.data(), bytes.size());
        break;
    }
    case Act::None:
        break;
    }
}

void Online::fail(const char *problem) {
    log("online: ", problem);
    endings_++;
    close();
    problem_ = problem;
}

void Online::host(const OnlineBox::Order &order) {
    leave();
    problem_ = "";
    if (!xl_socket_open(&socket_, port_)) {
        fail("The network port is in use, or there is no network");
        return;
    }
    std::array<uint8_t, 64> random = {};
    if (!xl_random(random.data(), random.size())) {
        fail("The console gave no random numbers");
        return;
    }
    const int players = static_cast<int>(std::clamp(order.number, 1U, uint32_t{XL_MOST_PLAYERS}));
    password_ = textOf(order.password);
    madePassword_.clear();
    if (order.isForAll && password_.empty()) {
        std::array<uint8_t, 8> dice = {};
        char made[XL_CODE_PASSWORD];
        if (!xl_random(dice.data(), dice.size())) {
            fail("The console gave no random numbers");
            return;
        }
        xl_make_code_password(dice.data(), made);
        password_ = madePassword_ = made;
    }
    hosted_ = std::make_unique<Hosted>();
    xl_server_start(&hosted_->server, textOf(order.text).c_str(), password_.c_str(), players, order.other != 0 ? 1 : 0,
                    random.data(), sendAsHost, this);
    xl_bots_start(&hosted_->bots, &hosted_->server, password_.c_str());
    log("online: hosting for ", players, " players");
    OnlineBox::Order own = order;
    copyText(own.password, password_.c_str());
    join(hostAddress, own);
    if (order.isForAll) {
        openWay();
    }
}

void Online::openWay() {
    if (!hosted_ || router_->state == XL_ROUTER_ASKING || router_->state == XL_ROUTER_OPEN) {
        return;
    }
    log("online: asking the router to let friends in");
    if (places_) {
        xl_router_open_at(router_.get(), port_, places_.get(), now_);
    } else {
        xl_router_open(router_.get(), port_, now_);
    }
}

void Online::followRouter() {
    xl_router_update(router_.get(), now_);
    if (router_->state == wayBefore_) {
        return;
    }
    wayBefore_ = router_->state;
    if (wayBefore_ == XL_ROUTER_OPEN) {
        log("online: the router lets friends in at port ", router_->outside.port);
    } else if (wayBefore_ == XL_ROUTER_FAILED) {
        log("online: the router does not let friends in, problem ", static_cast<int>(router_->problem));
    }
}

void Online::join(const xl_address &address, const OnlineBox::Order &order) {
    if (!isSame(address, hostAddress)) {
        leave();
        problem_ = "";
        if (isPretended(address) || !xl_socket_open(&socket_, 0)) {
            fail("There is no network");
            return;
        }
    }
    std::array<uint8_t, XL_KEY> random = {};
    if (!xl_random(random.data(), random.size())) {
        fail("The console gave no random numbers");
        return;
    }
    own_ = {};
    meAt_ = 0;
    ridden_ = XL_NO_VEHICLE;
    lookTurn_ = 0;
    worldNumber_ = 0;
    isPlayerNew_ = {};
    lookShown_ = {};
    buildShown_ = {};
    xl_client_join(client_.get(), &address, textOf(order.name).c_str(), textOf(order.password).c_str(), menu_.c_str(),
                   random.data(), sendAsPlayer, happened, this, now_);
    log("online: joining");
}

void Online::leave() {
    endings_ += client_->status == XL_OFFLINE ? 0U : 1U;
    xl_client_leave(client_.get());
    close();
}

/* The client keeps why it is over. */
void Online::close() {
    if (hosted_) {
        xl_server_stop(&hosted_->server);
        hosted_.reset();
        xl_router_close(router_.get(), now_);
    }
    xl_client_leave(client_.get());
    xl_socket_close(&socket_);
}

void Online::sendAsPlayer(void *context, const xl_address *to, const uint8_t *bytes, size_t size) {
    auto &self = *static_cast<Online *>(context);
    if (!isSame(*to, hostAddress)) {
        xl_socket_send(&self.socket_, to, bytes, size);
    } else if (self.hosted_ && size <= XL_PACKET) {
        std::array<uint8_t, XL_PACKET> copy; /* it is decrypted where it is */
        std::memcpy(copy.data(), bytes, size);
        xl_server_receive(&self.hosted_->server, &ownAddress, copy.data(), size, self.now_);
    }
}

void Online::sendAsHost(void *context, const xl_address *to, const uint8_t *bytes, size_t size) {
    auto &self = *static_cast<Online *>(context);
    if (!self.hosted_ || xl_bots_take(&self.hosted_->bots, to, bytes, size)) {
        return;
    }
    if (!isSame(*to, ownAddress)) {
        xl_socket_send(&self.socket_, to, bytes, size);
    } else if (size <= XL_PACKET) {
        std::array<uint8_t, XL_PACKET> copy;
        std::memcpy(copy.data(), bytes, size);
        xl_client_receive(self.client_.get(), &hostAddress, copy.data(), size, self.now_);
    }
}

void Online::happened(void *context, const xl_event *event) {
    auto &self = *static_cast<Online *>(context);
    if (event->kind == XL_EVENT_WORLD) {
        self.worldNumber_++;
        return;
    }
    if (event->kind == XL_EVENT_VOICE) {
        self.voice_.take(*event);
        return;
    }
    if ((event->kind == XL_EVENT_JOINED || event->kind == XL_EVENT_LEFT) && event->player < XL_MOST_PLAYERS) {
        self.isPlayerNew_.at(event->player) = true;
        self.voice_.forget(event->player);
    }
    if (event->kind != XL_EVENT_CUSTOM || event->number == XL_TOGETHER) { /* the rest is for another menu */
        self.box_->events.put(*event);
    }
}

void Online::receive() {
    constexpr int mostAtOnce = 2000;
    std::array<uint8_t, XL_PACKET + 1> packet;
    xl_address from = {};
    for (int i = 0; i < mostAtOnce && socket_.is_open; i++) {
        const size_t size = xl_socket_receive(&socket_, &from, packet.data(), packet.size());
        if (size == 0) {
            return;
        }
        if (isPretended(from)) {
            continue;
        }
        if (hosted_) {
            xl_server_receive(&hosted_->server, &from, packet.data(), size, now_);
        } else {
            xl_client_receive(client_.get(), &from, packet.data(), size, now_);
        }
    }
}

void Online::tellLook() {
    const uint32_t turn = box_->look.version();
    if (turn == lookTurn_) {
        return;
    }
    const auto look = std::make_unique<xl_look>();
    if (box_->look.read(*look)) {
        lookTurn_ = turn;
        look->count = std::min<uint16_t>(look->count, XL_LOOK);
        xl_client_set_look(client_.get(), look.get());
    }
}

void Online::tellMe() {
    constexpr uint64_t patience = 2000;
    OnlineBox::Me me;
    if (!box_->me.read(me) || me.time == 0) {
        return;
    }
    const uint64_t quiet = now_ - coreClockAt_;
    if (quiet > patience) { /* the game does not run at the moment */
        me.time += quiet * millisecond;
        me.state.flags |= XL_PAUSED;
        me.state.velocity = {};
    }
    if (me.time != meAt_) {
        meAt_ = me.time;
        ridden_ = me.state.vehicle;
        xl_client_set_state(client_.get(), &me.state, static_cast<uint32_t>(me.time / millisecond));
    }
}

void Online::tellVehicles() {
    for (int32_t place = 0; place < XL_OWN_VEHICLES; place++) {
        tellVehicle(place);
    }
}

void Online::tellVehicle(int32_t place) {
    Own &known = own_.at(static_cast<size_t>(place));
    OnlineBox::OwnVehicle &wanted = *ownCopy_;
    if (!box_->own[place].read(wanted)) {
        return;
    }
    wanted.build.count = std::min<uint16_t>(wanted.build.count, XL_PARTS);
    const bool isOther = wanted.serial != known.serial || (wanted.version == 0) != (known.version == 0);
    if (isOther) {
        if (known.version != 0 && xl_client_owns(client_.get(), known.id)) {
            xl_client_remove_vehicle(client_.get(), known.id);
        }
        known = {.version = wanted.version, .serial = wanted.serial};
        known.isWaiting = wanted.version != 0;
    }
    if (known.version == 0) {
        return;
    }
    /* A full game refuses new ones, and parked ones may have to go. The one that the player sits in comes back. */
    constexpr uint64_t patience = 1000;
    const bool isGone = !known.isWaiting && !xl_client_owns(client_.get(), known.id) &&
                        xl_client_vehicle(client_.get(), known.id) == nullptr;
    const bool isAgain = isGone && known.id == ridden_ && wanted.build.model != 0 && now_ - known.triedAt > patience;
    if (known.isWaiting || isAgain) {
        const bool isAdopted = wanted.adopted != XL_NO_VEHICLE && !isAgain;
        known.triedAt = now_;
        known.id = isAdopted ? wanted.adopted : xl_client_add_vehicle(client_.get(), &wanted.build);
        known.isWaiting = known.id == XL_NO_VEHICLE;
        if (isAdopted && wanted.build.model != 0) { /* it came together with the place */
            xl_client_set_build(client_.get(), known.id, &wanted.build);
        }
        __atomic_store_n(&box_->given[place].id, known.id, __ATOMIC_RELEASE);
        __atomic_store_n(&box_->given[place].serial, known.serial, __ATOMIC_RELEASE);
    } else if (wanted.version != known.version && wanted.build.model != 0) {
        xl_client_set_build(client_.get(), known.id, &wanted.build);
    }
    known.version = wanted.version;

    OnlineBox::Move move;
    if (box_->moves[place].read(move) && move.serial == known.serial && move.time != known.movedAt) {
        known.movedAt = move.time;
        xl_client_set_vehicle(client_.get(), known.id, &move.state, static_cast<uint32_t>(move.time / millisecond));
    }
}

void Online::startSearch() {
    xl_socket_close(&searcher_);
    asked_ = std::move(nextAsked_);
    nextAsked_.clear();
    *found_ = {};
    box_->found.write(*found_);
    if (!xl_socket_open(&searcher_, 0) || !xl_random(&searchToken_, sizeof searchToken_)) {
        xl_socket_close(&searcher_);
        problem_ = "There is no network";
        return;
    }
    searchStart_ = now_;
    searchAsked_ = 0;
}

void Online::search() {
    constexpr uint64_t length = 3000;
    constexpr uint64_t between = 600;
    if (!searcher_.is_open) {
        return;
    }
    std::array<uint8_t, XL_PACKET> packet;
    if (searchAsked_ == 0 || now_ - searchAsked_ >= between) {
        searchAsked_ = now_;
        const size_t size = xl_find(packet.data(), searchToken_);
        xl_socket_send_all(&searcher_, port_, packet.data(), size);
        for (const xl_address &address : asked_) {
            xl_socket_send(&searcher_, &address, packet.data(), size);
        }
    }
    xl_address from = {};
    for (int i = 0; i < 100; i++) {
        const size_t size = xl_socket_receive(&searcher_, &from, packet.data(), packet.size());
        if (size == 0) {
            break;
        }
        xl_game game = {};
        if (xl_found(&from, packet.data(), size, searchToken_, &game)) {
            add(game);
        }
    }
    if (now_ - searchStart_ >= length) {
        xl_socket_close(&searcher_);
    }
}

void Online::add(const xl_game &game) {
    for (int32_t i = 0; i < found_->count; i++) {
        if (isSame(found_->games[i].address, game.address)) {
            found_->games[i] = game;
            box_->found.write(*found_);
            return;
        }
    }
    if (found_->count < ol::count(found_->games)) {
        found_->games[found_->count++] = game;
        box_->found.write(*found_);
    }
}

void Online::showWay(online::Status &status) const {
    using online::Way;
    constexpr Way problems[] = {Way::None, Way::NoNetwork, Way::NoAnswer, Way::Refused, Way::Shared};
    copyText(status.madePassword, madePassword_.c_str());
    if (router_->state == XL_ROUTER_ASKING) {
        status.way = Way::Asking;
    } else if (router_->state == XL_ROUTER_FAILED) {
        status.way = problems[router_->problem];
    } else if (router_->state == XL_ROUTER_OPEN && xl_write_code(&router_->outside, password_.c_str(), status.code)) {
        status.way = Way::Open;
    }
}

void Online::showStatus() {
    online::Status status = {
        .state = stateOf(client_->status),
        .reason = client_->status == XL_OFFLINE ? client_->reason : XL_NO_REASON,
        .isHost = hosted_ != nullptr,
        .isPvp = client_->is_pvp != 0,
        .isSearching = searcher_.is_open != 0,
        .me = client_->me,
        .leader = client_->leader,
        .level = client_->level,
        .ping = static_cast<uint16_t>(std::min(client_->channel.ping, 9999U)),
        .worldNumber = client_->has_world ? worldNumber_ : 0,
        .endings = endings_,
        .world = client_->world,
    };
    if (client_->status != XL_JOINED) {
        status.me = XL_NOBODY;
        status.leader = XL_NOBODY;
    }
    std::ranges::copy(client_->rules, status.rules);
    copyText(status.game, client_->server_name);
    copyText(status.problem, problem_);
    xl_address shown = client_->server;
    if (hosted_) {
        showWay(status);
        status.practicePlayers = static_cast<uint8_t>(hosted_->bots.wanted);
        constexpr uint64_t between = 3000; /* it seldom changes, and asking for it needs a socket */
        if (placeAskedAt_ == 0 || now_ - placeAskedAt_ >= between) {
            placeAskedAt_ = now_;
            ownPlace_.port = xl_own_address(&ownPlace_) ? port_ : uint16_t{0};
        }
        if (ownPlace_.port != 0) {
            xl_write_address(&ownPlace_, status.address);
        }
    } else if (client_->status != XL_OFFLINE) {
        xl_write_address(&shown, status.address);
    }
    box_->status.write(status);
}

void Online::showView() {
    if (client_->status != XL_JOINED) {
        return;
    }
    online::View &view = view_->view;
    const auto time = static_cast<int64_t>(now_ * millisecond) + coreAhead_;
    view_->time = time > 0 ? static_cast<uint64_t>(time) : 0;
    for (uint8_t i = 0; i < XL_MOST_PLAYERS; i++) {
        const xl_player &player = client_->players[i];
        online::PlayerNow &shown = view.players[i];
        if (isPlayerNew_.at(i) || (player.is_here && player.look_version != lookShown_.at(i))) {
            online::PlayerInfo info;
            if (player.is_here) {
                copyText(info.name, player.name);
                copyText(info.menu, player.menu);
                info.lookVersion = player.look_version;
                info.look = player.look;
            }
            box_->players[i].write(info);
            isPlayerNew_.at(i) = false;
            lookShown_.at(i) = player.look_version;
        }
        shown = {.isHere = player.is_here && i != client_->me,
                 .level = player.level,
                 .ping = player.ping,
                 .info = box_->players[i].version()};
        shown.hasState = shown.isHere && xl_player_now(client_.get(), i, now_, &shown.state);
    }
    for (int i = 0; i < XL_MOST_VEHICLES; i++) {
        const xl_vehicle &vehicle = client_->vehicles[i];
        online::VehicleNow &shown = view.vehicles[i];
        const uint32_t build = vehicle.is_here ? (uint32_t{vehicle.id} << 8U) | vehicle.build_version : 0;
        if (build != buildShown_.at(static_cast<size_t>(i)) && vehicle.is_here) {
            vehicleCopy_->buildVersion = vehicle.build_version;
            vehicleCopy_->build = vehicle.build;
            box_->vehicles[i].write(*vehicleCopy_);
        }
        buildShown_.at(static_cast<size_t>(i)) = build;
        shown = {};
        if (vehicle.is_here) {
            shown.id = vehicle.id;
            shown.owner = vehicle.owner;
            shown.info = box_->vehicles[i].version();
            shown.hasState = xl_vehicle_now(client_.get(), &vehicle, now_, &shown.state) != 0;
        }
    }
    box_->view.write(*view_);
}

} // namespace ol::loader
