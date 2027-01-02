#include "check.hpp"

#include "ol/text.hpp"
#include "ol_loader/online.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <unistd.h>

using namespace ol;
using namespace ol::loader;

namespace {

constexpr uint16_t testPort = XL_PORT + 7; /* a friend code can name it */
uint64_t ahead;                            /* milliseconds that were skipped */

/* Only on this computer, so that no test ever asks a real router. */
constexpr uint16_t routerPort = 38713;
constexpr xl_router_places nowhere = {.own = {{127, 0, 0, 1}, 0},
                                      .search = {{127, 0, 0, 1}, 9},
                                      .gateways = {{{127, 0, 0, 1}, routerPort}, {{127, 0, 0, 1}, 9}}};

/* One console with a game and a loader. */
struct Console {
    explicit Console(const char *playerName) : name(playerName) {}

    void step() {
        box->clock = (xl_clock() * 1000) + aheadBy;
        online.poll(xl_clock() + ahead);
        for (xl_event event; box->events.take(event);) {
            events.push_back(event);
        }
    }

    [[nodiscard]] online::Status status() const {
        online::Status now;
        CHECK(box->status.read(now));
        return now;
    }

    [[nodiscard]] const online::View &view() {
        static OnlineBox::TimedView now;
        CHECK(box->view.read(now));
        return now.view;
    }

    void order(OnlineBox::Order order) {
        copyText(order.name, name);
        CHECK(box->orders.put(order));
    }

    void stand(float x) {
        OnlineBox::Me me = {.time = box->clock, .state = {}};
        me.state.position = {x, 20.0F, 5.0F};
        me.state.health = 100;
        box->me.write(me);
    }

    void share(uint32_t serial, uint32_t version, uint64_t model, uint16_t adopted = XL_NO_VEHICLE) {
        OnlineBox::OwnVehicle own = {.version = version, .serial = serial, .adopted = adopted, .build = {}};
        own.build.model = model;
        box->own[0].write(own);
    }

    void drive(uint32_t serial, float x) {
        OnlineBox::Move move = {.time = box->clock, .serial = serial, .state = {}};
        move.state.position = {x, 0.0F, 0.0F};
        move.state.rotation.w = 1.0F;
        box->moves[0].write(move);
    }

    [[nodiscard]] bool had(xl_event_kind kind) const {
        return std::ranges::any_of(events, [kind](const xl_event &event) { return event.kind == kind; });
    }

    const char *name;
    uint64_t aheadBy = 5'000'000; /* each game has a clock of its own */
    std::unique_ptr<OnlineBox> box = std::make_unique<OnlineBox>();
    Online online{Process(1), reinterpret_cast<uint64_t>(box.get()), "Vexx", testPort, {}, &nowhere};
    std::vector<xl_event> events;
};

template <typename Done> bool runUntil(std::initializer_list<Console *> consoles, Done done, int milliseconds = 3000) {
    for (int i = 0; i < milliseconds / 5; i++) {
        for (Console *const console : consoles) {
            console->step();
        }
        if (done()) {
            return true;
        }
        usleep(5000);
    }
    return false;
}

bool isJoined(const Console &console) {
    return console.status().state == online::State::Joined;
}

OnlineBox::Order hosting(const char *password = "") {
    OnlineBox::Order order = {.act = OnlineBox::Act::Host, .number = 12, .other = 1};
    copyText(order.text, "Test game");
    copyText(order.password, password);
    return order;
}

OnlineBox::Order joining(const char *password = "") {
    OnlineBox::Order order = {.act = OnlineBox::Act::Join, .address = {{127, 0, 0, 1}, testPort}};
    copyText(order.password, password);
    return order;
}

const online::VehicleNow *firstVehicle(Console &console) {
    for (const online::VehicleNow &vehicle : console.view().vehicles) {
        if (vehicle.id != XL_NO_VEHICLE) {
            return &vehicle;
        }
    }
    return nullptr;
}

} // namespace

TEST(tellsTheGameWhatTheFileCameWith) {
    online::Invite invite = inviteInFile();
    CHECK_EQUAL(invite.address, ""); /* nobody wrote into this one */
    CHECK_EQUAL(invite.password, "");
    copyText(invite.address, "192.168.0.20");
    const auto box = std::make_unique<OnlineBox>();
    const Online online(Process(1), reinterpret_cast<uint64_t>(box.get()), "Vexx", testPort, invite);
    online::Invite found;
    CHECK(box->invite.read(found));
    CHECK_EQUAL(found.address, "192.168.0.20");
}

/* When a newer version goes on in place of this file, it joins the same game. */
TEST(aNewerVersionGetsTheInviteToo) {
    std::string file = "some code XS-LINK-INVITE-1" + std::string(80, '\0') + " and more";
    const std::string before = file;
    giveInviteTo(file);
    CHECK(file == before); /* nobody wrote into this one */
}

TEST(countsHowOftenItWasOver) {
    Console console("Nova");
    console.step();
    CHECK_EQUAL(console.status().endings, 0U);
    console.order(hosting());
    CHECK(runUntil({&console}, [&] { return isJoined(console); }));
    CHECK_EQUAL(console.status().endings, 0U);
    console.order({.act = OnlineBox::Act::Leave});
    CHECK(runUntil({&console}, [&] { return !isJoined(console); }));
    CHECK_EQUAL(console.status().endings, 1U);
}

TEST(asksAServerThatTheSearchDoesNotFind) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting());
    CHECK(runUntil({&host}, [&] { return isJoined(host); }));
    guest.order({.act = OnlineBox::Act::Ask, .address = {{127, 0, 0, 1}, testPort}});
    guest.order({.act = OnlineBox::Act::Search});
    const auto asked = [&] {
        OnlineBox::Found found;
        return guest.box->found.read(found) && found.count > 0 &&
               std::ranges::any_of(found.games, [](const xl_game &game) { return game.address.ip[0] == 127; });
    };
    CHECK(runUntil({&host, &guest}, asked));
}

/* --- Friends from anywhere --- */

namespace {

/* A pretend router that knows NAT-PMP. */
struct Router {
    Router() { CHECK(xl_socket_open_local(&socket, routerPort)); }
    ~Router() { xl_socket_close(&socket); }
    Router(const Router &) = delete;
    Router &operator=(const Router &) = delete;

    void step() {
        std::array<uint8_t, 64> in = {};
        xl_address from = {};
        const size_t size = xl_socket_receive(&socket, &from, in.data(), in.size());
        if (size == 2) {
            const std::array<uint8_t, 12> out = {0, 128, 0, 0, 0, 0, 0, 1, 203, 0, 113, 77};
            xl_socket_send(&socket, &from, out.data(), out.size());
        } else if (size == 12) {
            isOpen = in[10] != 0 || in[11] != 0;
            const std::array<uint8_t, 16> out = {0, 129, 0, 0, 0, 0, 0, 1, in[4], in[5], in[4], in[5], 0, 0, 14, 16};
            xl_socket_send(&socket, &from, out.data(), out.size());
        }
    }

    xl_socket socket = {};
    bool isOpen = false;
};

/* With a clock that runs faster, as a router has some seconds to answer. */
template <typename Done> bool waitForRouter(Console &console, Router &router, Done done) {
    for (int i = 0; i < 1200; i++) {
        ahead += 10;
        console.step();
        router.step();
        if (done()) {
            return true;
        }
    }
    return false;
}

OnlineBox::Order hostingForAll(const char *password = "") {
    OnlineBox::Order order = hosting(password);
    order.isForAll = true;
    return order;
}

} // namespace

TEST(givesACodeToFriends) {
    Router router;
    Console host("Nova");
    host.order(hostingForAll());
    host.step();
    CHECK(host.status().way == online::Way::Asking);
    CHECK_EQUAL(host.status().code, "");
    CHECK(waitForRouter(host, router, [&] { return host.status().way == online::Way::Open; }));
    CHECK(router.isOpen);
    const online::Status status = host.status();
    xl_address address = {};
    char password[XL_CODE_PASSWORD];
    CHECK(xl_read_code(status.code, &address, password));
    CHECK_EQUAL(int{address.ip[0]}, 203);
    CHECK_EQUAL(int{address.ip[3]}, 77);
    CHECK_EQUAL(address.port, testPort);
    CHECK_EQUAL(std::strlen(status.madePassword), 7U);
    CHECK_EQUAL(std::string(password), status.madePassword);

    /* What is in the code lets somebody in, and nothing else does. */
    Console guest("Sam");
    guest.order(joining("wrong"));
    CHECK(runUntil({&host, &guest}, [&] { return guest.status().reason == XL_WRONG_PASSWORD; }));
    guest.order(joining(password));
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(guest); }));
    CHECK(guest.status().way == online::Way::None);
    CHECK_EQUAL(guest.status().code, "");

    host.order({.act = OnlineBox::Act::Leave});
    CHECK(waitForRouter(host, router, [&] { return !router.isOpen; }));
    CHECK(host.status().way == online::Way::None);
    CHECK_EQUAL(host.status().code, "");
}

TEST(keepsThePasswordOfTheHost) {
    Router router;
    Console host("Nova");
    host.order(hostingForAll("my own words"));
    CHECK(waitForRouter(host, router, [&] { return host.status().way == online::Way::Open; }));
    CHECK_EQUAL(host.status().madePassword, "");
    xl_address address = {};
    char password[XL_CODE_PASSWORD];
    CHECK(xl_read_code(host.status().code, &address, password));
    CHECK_EQUAL(std::string(password), "");

    /* The one from the last time makes the same code again. */
    const std::string first = host.status().code;
    host.order(hostingForAll("0000ABC"));
    host.step();
    CHECK(waitForRouter(host, router, [&] { return host.status().way == online::Way::Open; }));
    const std::string second = host.status().code;
    CHECK(first != second);
    host.order(hostingForAll("0000ABC"));
    host.step();
    CHECK(waitForRouter(host, router, [&] { return host.status().way == online::Way::Open; }));
    CHECK_EQUAL(second, host.status().code);
}

TEST(aGameAtHomeCanBeOpenedLater) {
    Router router;
    Console host("Nova");
    host.order({.act = OnlineBox::Act::Open}); /* nothing is there to open */
    host.step();
    CHECK(host.status().way == online::Way::None);
    host.order(hosting());
    CHECK(runUntil({&host}, [&] { return isJoined(host); }));
    CHECK(host.status().way == online::Way::None);
    host.order({.act = OnlineBox::Act::Open});
    CHECK(waitForRouter(host, router, [&] { return host.status().way == online::Way::Open; }));
}

TEST(tellsWhenTheRouterDoesNotAnswer) {
    Console host("Nova");
    {
        Router none;
        xl_socket_close(&none.socket);
        host.order(hostingForAll());
        CHECK(waitForRouter(host, none, [&] { return host.status().way == online::Way::NoAnswer; }));
    }
    CHECK(isJoined(host)); /* those at home can still come */
    Router router;
    host.order({.act = OnlineBox::Act::Open});
    CHECK(waitForRouter(host, router, [&] { return host.status().way == online::Way::Open; }));
}

TEST(startsWithoutAnyGame) {
    Console console("Nova");
    console.step();
    CHECK(console.status().state == online::State::Offline);
    CHECK_EQUAL(console.status().problem, "");
    CHECK(console.box->beat > 0);
}

TEST(hostsAGameThatAnotherConsoleJoins) {
    Console host("Nova");
    Console guest("Sam");
    guest.aheadBy = 900'000'000;
    host.order(hosting("secret"));
    CHECK(runUntil({&host}, [&] { return isJoined(host); }));
    CHECK(host.status().isHost);
    CHECK(host.status().isPvp);
    CHECK_EQUAL(host.status().game, "Test game");

    guest.order(joining("secret"));
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(guest) && host.had(XL_EVENT_JOINED); }));
    CHECK(!guest.status().isHost);
    const uint8_t me = guest.status().me;
    CHECK(runUntil({&host, &guest}, [&] {
        host.stand(10.0F);
        guest.stand(50.0F);
        return host.view().players[me].hasState && guest.view().players[host.status().me].hasState;
    }));
    CHECK_EQUAL(host.view().players[me].state.position.x, 50.0F);
    CHECK_EQUAL(guest.view().players[host.status().me].state.position.x, 10.0F);
    CHECK(!host.view().players[host.status().me].isHere);
    online::PlayerInfo info;
    CHECK(host.box->players[me].read(info));
    CHECK_EQUAL(info.name, "Sam");
    CHECK_EQUAL(info.menu, "Vexx");

    OnlineBox::Order chat = {.act = OnlineBox::Act::Chat};
    copyText(chat.text, "Hello");
    guest.order(chat);
    CHECK(runUntil({&host, &guest}, [&] { return host.had(XL_EVENT_CHAT); }));
    guest.order({.act = OnlineBox::Act::Hit, .player = host.status().me, .number = 30, .other = 7});
    CHECK(runUntil({&host, &guest}, [&] { return host.had(XL_EVENT_HIT); }));

    guest.order({.act = OnlineBox::Act::Leave});
    CHECK(runUntil({&host, &guest}, [&] { return host.had(XL_EVENT_LEFT); }));
    CHECK(guest.status().state == online::State::Offline);
    CHECK(!host.view().players[me].isHere);
}

TEST(tellsWhyItCannotJoin) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting("secret"));
    CHECK(runUntil({&host}, [&] { return isJoined(host); }));
    guest.order(joining("wrong"));
    CHECK(runUntil({&host, &guest}, [&] { return guest.status().reason == XL_WRONG_PASSWORD; }));
    CHECK(guest.status().state == online::State::Offline);

    Console second("Kim");
    second.order(hosting());
    second.step();
    CHECK(second.status().state == online::State::Offline);
    CHECK(std::strlen(second.status().problem) > 0);
}

TEST(tellsTheOthersWhenTheHostLeaves) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting());
    guest.order(joining());
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(host) && isJoined(guest); }));
    host.order({.act = OnlineBox::Act::Leave});
    CHECK(runUntil({&host, &guest}, [&] { return !isJoined(guest); }));
    CHECK(guest.status().reason == XL_CLOSED);
    CHECK(host.status().reason == XL_LEFT);
    CHECK(!host.status().isHost);
}

TEST(sharesAVehicleAndLooks) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting());
    guest.order(joining());
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(host) && isJoined(guest); }));
    host.share(1, 1, 0x1234);
    CHECK(runUntil({&host, &guest}, [&] {
        host.drive(1, 40.0F);
        const online::VehicleNow *const vehicle = firstVehicle(guest);
        return vehicle && vehicle->hasState;
    }));
    const online::VehicleNow car = *firstVehicle(guest);
    CHECK_EQUAL(car.owner, host.status().me);
    CHECK_EQUAL(car.state.position.x, 40.0F);
    CHECK_EQUAL(host.box->given[0].id, car.id);
    CHECK_EQUAL(host.box->given[0].serial, 1U);
    online::VehicleInfo info;
    CHECK(guest.box->vehicles[0].read(info));
    CHECK_EQUAL(info.build.model, 0x1234U);

    /* Other parts on it. */
    host.box->own[0].value.build.count = 1;
    host.box->own[0].value.build.parts[0] = 77;
    host.box->own[0].value.version = 2;
    CHECK(runUntil({&host, &guest}, [&] {
        return guest.box->vehicles[0].read(info) && info.build.count == 1 && info.build.parts[0] == 77;
    }));
    CHECK_EQUAL(firstVehicle(guest)->id, car.id);

    /* Another one in the same place. */
    host.share(2, 1, 0x5678);
    CHECK(runUntil({&host, &guest}, [&] {
        const online::VehicleNow *const vehicle = firstVehicle(guest);
        return vehicle && vehicle->id != car.id;
    }));
    host.share(2, 0, 0);
    CHECK(runUntil({&host, &guest}, [&] { return !firstVehicle(guest); }));

    xl_look look = {.model = 99, .count = 2, .numbers = {5, 6}};
    guest.box->look.write(look);
    online::PlayerInfo person;
    CHECK(runUntil({&host, &guest},
                   [&] { return host.box->players[guest.status().me].read(person) && person.look.model == 99; }));
    CHECK_EQUAL(person.look.numbers[1], 6U);
}

/* Somebody takes the wheel and changes the car before the loader has seen either. */
TEST(tellsAChangeThatComesWithTheWheel) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting());
    guest.order(joining());
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(host) && isJoined(guest); }));
    host.share(1, 1, 0x1234);
    CHECK(runUntil({&host, &guest}, [&] { return firstVehicle(guest) != nullptr; }));
    const uint16_t id = firstVehicle(guest)->id;
    CHECK(runUntil({&host, &guest}, [&] { /* in the seat, it becomes theirs */
                                          OnlineBox::Me me = {.time = guest.box->clock, .state = {}};
                                          me.state.vehicle = id;
                                          me.state.seat = XL_DRIVER;
                                          guest.box->me.write(me);
                                          const online::VehicleNow *const vehicle = firstVehicle(guest);
                                          return vehicle && vehicle->owner == guest.status().me;
    }));
    guest.share(1, 1, 0x5678, id);
    online::VehicleInfo info;
    CHECK(runUntil({&host, &guest}, [&] { return host.box->vehicles[0].read(info) && info.build.model == 0x5678U; }));
}

/* A full game may have refused the vehicle that somebody drives, or taken it away. */
TEST(bringsBackTheVehicleOfThePlayer) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting());
    guest.order(joining());
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(host) && isJoined(guest); }));
    constexpr uint16_t unknown = 0x2fe;
    guest.share(1, 1, 0x1234, unknown);
    CHECK(runUntil({&host, &guest}, [&] { return guest.box->given[0].serial == 1; }));
    CHECK_EQUAL(guest.box->given[0].id, unknown);
    CHECK(!runUntil({&host, &guest}, [&] { return firstVehicle(host) != nullptr; }, 1300)); /* nobody sits in it */
    CHECK(runUntil({&host, &guest}, [&] {
        OnlineBox::Me me = {.time = guest.box->clock, .state = {}};
        me.state.vehicle = static_cast<uint16_t>(guest.box->given[0].id);
        me.state.seat = XL_DRIVER;
        guest.box->me.write(me);
        guest.drive(1, 30.0F);
        const online::VehicleNow *const vehicle = firstVehicle(host);
        return vehicle && vehicle->hasState;
    }));
    CHECK(guest.box->given[0].id != unknown);
    CHECK_EQUAL(firstVehicle(host)->id, guest.box->given[0].id);
    online::VehicleInfo info;
    CHECK(host.box->vehicles[0].read(info));
    CHECK_EQUAL(info.build.model, 0x1234U);
}

TEST(findsGamesNearby) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting("secret"));
    guest.order({.act = OnlineBox::Act::Search});
    guest.step();
    CHECK(guest.status().isSearching);
    OnlineBox::Found found;
    /* Not every test computer lets a program send to all others. */
    if (runUntil({&host, &guest}, [&] { return guest.box->found.read(found) && found.count > 0; }, 2000)) {
        CHECK_EQUAL(found.games[0].name, "Test game");
        CHECK_EQUAL(found.games[0].has_password, 1);
        CHECK_EQUAL(found.games[0].address.port, testPort);
    }
    CHECK(runUntil({&host, &guest}, [&] { return !guest.status().isSearching; }, 4000));
}

TEST(hasPracticePlayers) {
    Console host("Nova");
    host.order(hosting("secret"));
    host.order({.act = OnlineBox::Act::Practice, .number = 12});
    const auto count = [&] {
        int here = 0;
        for (const online::PlayerNow &player : host.view().players) {
            here += player.isHere && player.hasState ? 1 : 0;
        }
        return here;
    };
    CHECK(runUntil(
        {&host},
        [&] {
            host.stand(static_cast<float>(host.box->clock % 1'000'000) / 1'000'000.0F);
            return isJoined(host) && count() == 11; /* there is room for twelve with the host */
        },
        20000));
    CHECK_EQUAL(host.status().practicePlayers, 12);
    host.order({.act = OnlineBox::Act::Practice, .number = 0});
    CHECK(runUntil({&host}, [&] { return count() == 0; }, 10000));
}

TEST(goesOnWhileTheGameStandsStill) {
    Console host("Nova");
    Console guest("Sam");
    host.order(hosting());
    guest.order(joining());
    CHECK(runUntil({&host, &guest}, [&] { return isJoined(host) && isJoined(guest); }));
    guest.stand(3.0F);
    const uint8_t me = guest.status().me;
    for (int i = 0; i < 560; i++) { /* the clock of the guest's game stops */
        host.step();
        guest.online.poll(xl_clock() + ahead);
        usleep(5000);
    }
    CHECK(host.view().players[me].hasState);
    CHECK((host.view().players[me].state.flags & XL_PAUSED) != 0);
}
