#include "check.hpp"
#include "fake_lan.hpp"

#include "ol_loader/online.hpp"
#include "online/cars.hpp"
#include "online/players.hpp"

#include <cmath>
#include <memory>
#include <unistd.h>

/* The menu, what the loader does for it, and the network of this computer, all at once. Only the game is pretended. */

using namespace ol;

namespace {

using Lan = FakeLan;
using Street = FakeStreet;
using loader::Online;

constexpr auto redCar = static_cast<uint64_t>(VehicleModel::Banshee);

/* Another one for each part of the tests, as they can run at the same time. */
const auto testPort = static_cast<uint16_t>(38700 + (getpid() % 4000));

/* Two consoles. The first one is the pretended game with the menu, the other one only has a loader. */
struct Consoles {
    std::unique_ptr<Online> first;
    std::unique_ptr<OnlineBox> otherBox = std::make_unique<OnlineBox>();
    std::unique_ptr<Online> other;
    uint64_t now = 1'000;

    explicit Consoles(const char *settings) {
        test::start(settings);
        Lan::use();
        test::putRest(needs<lan::puppetNeeds, lan::carNeeds, Inventory::weaponNeeds, Vehicle::seatNeeds>);
        Lan::box() = {};
        first = std::make_unique<Online>(loader::Process(), reinterpret_cast<uint64_t>(&Lan::box()), "Vexx", testPort);
        other = std::make_unique<Online>(loader::Process(), reinterpret_cast<uint64_t>(otherBox.get()), "Another menu",
                                         testPort);
    }

    /* A frame of the game, with what the loaders do in that time. */
    void frame() {
        for (int32_t i = 0; i < 3; i++) {
            now += i == 0 ? 14 : 10;
            first->poll(now);
            other->poll(now);
            if (i == 0) {
                otherBox->clock = now * 1000;
            }
        }
        Lan::frameAt(now * 1000);
    }

    void frames(int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            frame();
        }
    }

    /* What the other player does. */
    void tell(xl_player_state state) const { otherBox->me.write({.time = now * 1000, .state = state}); }

    void joinOther() const {
        OnlineBox::Order order = {.act = OnlineBox::Act::Join, .address = {{127, 0, 0, 1}, testPort}};
        copyText(order.name, "Ben");
        otherBox->orders.put(order);
        xl_look look = {};
        look.model = Lan::human;
        otherBox->look.write(look);
    }

    [[nodiscard]] online::State otherState() const { return otherBox->status.value.state; }
};

void hostGame() {
    test::openMenu();
    CHECK(test::choose("LINK"));
    CHECK(test::choose("Host a game"));
}

int32_t shownPeople() {
    int32_t found = 0;
    for (int32_t slot = 0; slot < Street::next; slot++) {
        found += Street::isGone(Street::person(slot)) ? 0 : 1;
    }
    return found;
}

} // namespace

TEST(practicePlayersFollow) {
    Consoles all("online_practice=12\nonline_shown=31\n");
    all.frames(5);
    hostGame();
    all.frames(5);
    CHECK_EQUAL(static_cast<int>(online::status().state), static_cast<int>(online::State::Joined));
    CHECK(online::status().isHost);

    /* The player walks on a circle, and those who copy them are never far away. */
    const Player player = Player::current();
    Vec3 place = fake::playerPosition;
    int32_t here = 0;
    for (int32_t i = 0; i < 1800; i++) {
        const float angle = static_cast<float>(i) * 0.01F;
        const Vec3 velocity = {.x = std::cos(angle) * 3.0F, .y = std::sin(angle) * 3.0F};
        place = place + (velocity * Lan::step);
        Lan::bodyOf(player).velocity = velocity;
        Street::placePlayer(place);
        all.frame();
        if (i == 1200) {
            here = Street::next;
            Lan::moves = 0;
        }
    }
    CHECK_EQUAL(shownPeople(), 12);
    CHECK_EQUAL(Street::next, here);
    int32_t known = 0;
    for (const online::PlayerNow &now : online::view().players) {
        known += now.isHere && now.hasState ? 1 : 0;
    }
    CHECK_EQUAL(known, 12);

    online::leave();
    all.frames(5);
    CHECK_EQUAL(static_cast<int>(online::status().state), static_cast<int>(online::State::Offline));
    CHECK_EQUAL(shownPeople(), 0);
}

TEST(twoConsolesPlay) {
    Consoles all("online_name=Nova\n");
    all.frames(5);
    hostGame();
    all.frames(5);
    all.joinOther();
    xl_player_state state = {};
    state.position = {12.0F, -2.0F, 30.0F};
    state.health = 100;
    all.tell(state);
    all.frames(60);
    CHECK_EQUAL(static_cast<int>(all.otherState()), static_cast<int>(online::State::Joined));
    CHECK_EQUAL(shownPeople(), 1);
    CHECK(test::shows("Ben is here"));

    /* The other one runs on a large circle. Their body here is where they were a moment before. */
    const Person ben = Street::person(Street::next - 1);
    float worst = 0.0F;
    Lan::moves = 0;
    for (int32_t i = 0; i < 600; i++) {
        const float angle = static_cast<float>(i) * 0.015F;
        constexpr float speed = 4.0F;
        state.velocity = {std::cos(angle) * speed, std::sin(angle) * speed, 0.0F};
        state.heading = withinTurn(angle - (pi / 2.0F));
        state.position.x += state.velocity.x * Lan::step;
        state.position.y += state.velocity.y * Lan::step;
        all.tell(state);
        all.frame();
        if (i > 60) {
            worst = std::max(worst, ben.distanceTo(lan::vectorOf(state.position)));
        }
    }
    CHECK(worst < 2.0F);
    CHECK_EQUAL(Lan::moves, 0);

    /* They write, and are written to. */
    OnlineBox::Order chat = {.act = OnlineBox::Act::Chat};
    copyText(chat.text, "hello there");
    all.otherBox->orders.put(chat);
    online::chat("hi Ben");
    all.frames(10);
    CHECK(test::shows("hello there"));
    bool gotIt = false;
    xl_event event;
    while (all.otherBox->events.take(event)) {
        gotIt |= event.kind == XL_EVENT_CHAT && sameText(event.text, "hi Ben");
    }
    CHECK(gotIt);

    /* A hit arrives on the other side. */
    Lan::bodyOf(ben).health = 200;
    test::put(menu::natives::entityHurtBy, +[](NativeContext *context) { context->result[0].u = 1; });
    test::put(menu::natives::entityForgetHurt, +[](NativeContext *) {});
    all.frames(3);
    Lan::bodyOf(ben).health = 100;
    all.frames(10);
    int32_t percent = 0;
    while (all.otherBox->events.take(event)) {
        percent += event.kind == XL_EVENT_HIT ? static_cast<int32_t>(event.number) : 0;
    }
    CHECK_EQUAL(percent, 50);

    OnlineBox::Order leave = {.act = OnlineBox::Act::Leave};
    all.otherBox->orders.put(leave);
    all.frames(10);
    CHECK_EQUAL(shownPeople(), 0);
    CHECK(test::shows("Ben has left"));
}

TEST(aCarChangesHands) {
    Consoles all("online_name=Nova\n");
    all.frames(5);
    hostGame();
    all.frames(5);
    all.joinOther();
    xl_player_state state = {};
    state.position = {12.0F, -2.0F, 30.0F};
    state.health = 100;
    all.tell(state);
    all.frames(60);

    /* The player drives, and the other console sees the car. */
    Street::addModel(redCar);
    const Vehicle car = Street::addCar(fake::playerPosition + Vec3{.x = 4.0F});
    Street::sit(Player::current(), car, seats::driver);
    Lan::bodyOf(car).velocity = {.y = 5.0F};
    all.frames(40);
    const uint16_t id = lan::cars.idOf(car);
    CHECK(id != XL_NO_VEHICLE);
    const auto placeOfCar = [&all, id] {
        for (int32_t i = 0; i < XL_MOST_VEHICLES; i++) {
            if (all.otherBox->view.value.view.vehicles[i].id == id) {
                return i;
            }
        }
        return -1;
    };
    const int32_t place = placeOfCar();
    CHECK(place >= 0);
    const online::VehicleNow &seen = all.otherBox->view.value.view.vehicles[std::max(place, 0)];
    CHECK_EQUAL(seen.owner, online::status().me);
    CHECK(std::abs(seen.state.position.y - car.position().y) < 1.2F);

    /* The player gets out, and the other one drives away with it. */
    Street::getOut(Player::current());
    Lan::bodyOf(car).velocity = {};
    all.frames(10);
    state.vehicle = id;
    state.seat = XL_DRIVER;
    OnlineBox::OwnVehicle adopted = {.version = 1, .serial = 1, .adopted = id, .build = {}};
    xl_vehicle_state drive = seen.state;
    drive.velocity = {8.0F, 0.0F, 0.0F};
    for (int32_t i = 0; i < 150; i++) {
        drive.position.x += drive.velocity.x * Lan::step;
        state.position = drive.position;
        all.tell(state);
        if (seen.owner == all.otherBox->status.value.me) {
            if (all.otherBox->own[0].value.version == 0) {
                all.otherBox->own[0].write(adopted);
            }
            all.otherBox->moves[0].write({.time = all.now * 1000, .serial = 1, .state = drive});
        }
        all.frame();
    }
    CHECK(lan::cars.isOthers(car));
    CHECK(car.distanceTo(lan::vectorOf(drive.position)) < 2.5F);
    CHECK(Street::isIn(Street::person(1), car, seats::driver) || Street::isIn(Street::person(0), car, seats::driver));
    CHECK_EQUAL(static_cast<int>(Street::carModels.size()), 0); /* it is the same car, not another one */
}
