#include "check.hpp"
#include "fake_lan.hpp"

#include "online/cars.hpp"
#include "online/players.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

/* Somebody runs or drives in their game, and this one shows it, over an internet that is late, uneven and loses
 * packets. Nobody may skip around because of it. */

using namespace ol;

namespace {

using Lan = FakeLan;
using Street = FakeStreet;

constexpr float turnsPerSecond = 8.0F; /* radians, of somebody on foot */

/* The same numbers in each run. */
class Dice {
  public:
    uint32_t operator()(uint32_t sides) {
        now_ ^= now_ << 13U;
        now_ ^= now_ >> 17U;
        now_ ^= now_ << 5U;
        return now_ % sides;
    }
    float part() { return static_cast<float>((*this)(10000)) / 10000.0F; }

  private:
    uint32_t now_ = 77;
};

/* How bad the way is, each in milliseconds. */
struct Way {
    int32_t here;   /* from the host to this game */
    int32_t there;  /* from the other one to the host */
    int32_t jitter; /* that one packet may take longer */
    int32_t lost;   /* of a thousand */
    int32_t burst;  /* for which Wi-Fi holds all of them back at most, now and then */
};

/* Where somebody is who goes wherever they like. */
struct Mover {
    Vec3 place{.x = 20.0F, .y = 10.0F, .z = 30.0F};
    float heading = 0.0F;
    float speed = 0.0F;
    float bend = 0.0F; /* of a car, radians per second */

    [[nodiscard]] Vec3 velocity() const { return {.x = -std::sin(heading) * speed, .y = std::cos(heading) * speed}; }
};

class Journey {
  public:
    Journey(bool isOnFoot, Dice &dice) : isOnFoot_(isOnFoot), dice_(dice) {}

    /* A millisecond further. */
    void step() {
        constexpr float second = 1000.0F;
        if (--left_ <= 0) {
            choose();
        }
        const float change = (isOnFoot_           ? (goal_ > now.speed ? 14.0F : 22.0F)
                              : goal_ > now.speed ? 6.0F
                                                  : 10.0F) /
                             second;
        now.speed += clamp(goal_ - now.speed, -change, change);
        if (isOnFoot_) {
            const float turn = std::remainder(face_ - now.heading, 2.0F * pi);
            now.heading += clamp(turn, -turnsPerSecond / second, turnsPerSecond / second);
        } else {
            const float wanted =
                now.speed > 0.5F ? bend_ * std::min(1.0F, 9.0F / ((std::fabs(bend_) * now.speed) + 0.01F)) : 0.0F;
            now.bend += clamp(wanted - now.bend, -2.5F / second, 2.5F / second);
            now.heading += now.bend / second;
        }
        now.place = now.place + (now.velocity() * (1.0F / second));
        past.push_back(now);
    }

    Mover now;
    std::vector<Mover> past; /* one for each millisecond */

  private:
    void choose() {
        constexpr float speeds[] = {0.0F, 1.5F, 3.7F, 3.7F, 6.4F, 6.4F};
        if (isOnFoot_) {
            goal_ = speeds[dice_(6)];
            face_ += dice_(3) == 0 ? 3.0F : (dice_.part() - 0.5F) * 2.5F;
            left_ = 500 + static_cast<int32_t>(dice_(1800));
        } else {
            goal_ = dice_(5) == 0 ? 0.0F : 8.0F + static_cast<float>(dice_(20));
            bend_ = dice_(2) == 0 ? 0.0F : (dice_.part() - 0.5F) * 1.6F;
            left_ = 1200 + static_cast<int32_t>(dice_(2600));
        }
    }

    bool isOnFoot_;
    Dice &dice_;
    float goal_ = 0.0F;
    float face_ = 0.0F;
    float bend_ = 0.0F;
    int32_t left_ = 0;
};

/* Two players and a host, with the packets between them. */
class Internet {
  public:
    static constexpr xl_address server = {{10, 0, 0, 1}, XL_PORT};

    Internet(const Way &way, Dice &dice) : way_(way), dice_(dice) {
        uint8_t random[64];
        fill(random, sizeof random);
        xl_server_start(host_.get(), "Test", "", 8, 1, random, answer, this);
        for (int32_t i = 0; i < 2; i++) {
            fill(random, 32);
            people_[i].net = this;
            people_[i].number = i;
            xl_client_join(players[i].get(), &server, "Somebody", "", "Test", random, ask, nullptr, &people_[i], now);
        }
    }

    /* A millisecond further. */
    void step() {
        now++;
        for (size_t i = 0; i < mail_.size();) {
            if (mail_[i].at > now) {
                i++;
                continue;
            }
            Mail one = mail_[i]; /* it is read in its place */
            mail_.erase(mail_.begin() + static_cast<std::ptrdiff_t>(i));
            if (one.isUp) {
                const xl_address from = addressOf(one.player);
                xl_server_receive(host_.get(), &from, one.bytes.data(), one.bytes.size(), now);
            } else {
                arrived_[one.player].push_back(one.bytes);
            }
        }
        if (now % 5 == 0) {
            xl_server_update(host_.get(), now);
        }
    }

    /* What the loader does each 10 ms. */
    void look(int32_t player) {
        for (std::vector<uint8_t> &bytes : arrived_[player]) { /* read in their place */
            xl_client_receive(players[player].get(), &server, bytes.data(), bytes.size(), now);
        }
        arrived_[player].clear();
        xl_client_update(players[player].get(), now);
    }

    uint64_t now = 1000;
    std::unique_ptr<xl_client> players[2] = {std::make_unique<xl_client>(), std::make_unique<xl_client>()};

  private:
    struct Mail {
        uint64_t at;
        int32_t player;
        bool isUp;
        std::vector<uint8_t> bytes;
    };
    struct One {
        Internet *net;
        int32_t number;
    };

    static xl_address addressOf(int32_t player) { return {{10, 0, 0, static_cast<uint8_t>(2 + player)}, 1}; }

    void fill(uint8_t *bytes, size_t size) {
        for (size_t i = 0; i < size; i++) {
            bytes[i] = static_cast<uint8_t>(dice_(256));
        }
    }

    void post(int32_t player, bool isUp, const uint8_t *bytes, size_t size) {
        if (static_cast<int32_t>(dice_(1000)) < way_.lost / 2) {
            return;
        }
        const float late = dice_.part();
        uint64_t at = now + static_cast<uint64_t>(player == 0 ? way_.here : way_.there);
        at += static_cast<uint64_t>(late * late * late * static_cast<float>(way_.jitter));
        if (way_.burst != 0) {
            uint64_t &held = held_[player][isUp ? 1 : 0];
            uint64_t &next = nextHeld_[player][isUp ? 1 : 0];
            if (now >= next) {
                held = now + 30 + dice_(static_cast<uint32_t>(way_.burst));
                next = held + 400 + dice_(2500);
            }
            at += now < held ? held - now : 0;
        }
        mail_.push_back({.at = at, .player = player, .isUp = isUp, .bytes = {bytes, bytes + size}});
    }

    static void ask(void *context, const xl_address *, const uint8_t *bytes, size_t size) {
        const One &one = *static_cast<One *>(context);
        one.net->post(one.number, true, bytes, size);
    }
    static void answer(void *context, const xl_address *to, const uint8_t *bytes, size_t size) {
        static_cast<Internet *>(context)->post(to->ip[3] - 2, false, bytes, size);
    }

    Way way_;
    Dice &dice_;
    std::unique_ptr<xl_server> host_ = std::make_unique<xl_server>();
    One people_[2] = {};
    std::vector<Mail> mail_;
    std::vector<std::vector<uint8_t>> arrived_[2];
    uint64_t held_[2][2] = {};
    uint64_t nextHeld_[2][2] = {};
};

/* How it looked here. */
struct Look {
    int32_t skips = 0;      /* pictures after which the way in one was suddenly another */
    int32_t backwards = 0;  /* pictures in which somebody went back */
    float worstSkip = 0.0F; /* metres in one picture */
    float behind = 0.0F;    /* milliseconds */
    float off = 0.0F;       /* metres from their way, 99 of 100 times less */
    int32_t placed = 0;     /* how often they were just put there */
};

/* In the same house, and with a host far away and Wi-Fi on both ends. */
constexpr Way ways[] = {
    {.here = 2, .there = 2, .jitter = 2, .lost = 0, .burst = 0},
    {.here = 80, .there = 70, .jitter = 60, .lost = 50, .burst = 130},
};

constexpr uint64_t redCar = static_cast<uint64_t>(VehicleModel::Banshee);

/* Plays for a minute, and looks at the one who moves here. */
Look watch(const Way &way, bool isOnFoot) {
    constexpr int32_t length = 60'000; /* milliseconds */
    constexpr int32_t start = 8'000;
    constexpr int32_t second = 1000;
    constexpr uint64_t coreStart = 1'000'000; /* microseconds; the clock of the game and of the net run alike */
    test::start();
    Lan::use();
    test::putRest(needs<lan::puppetNeeds, lan::carNeeds, Inventory::weaponNeeds, Vehicle::seatNeeds>);
    Street::addModel(redCar);
    Street::placePlayer({.x = 20.0F, .y = 0.0F, .z = 30.0F});
    Dice dice;
    Journey journey(isOnFoot, dice);
    Internet net(way, dice);
    xl_client &them = *net.players[1];
    xl_client &us = *net.players[0];
    Lan::join();
    online::View &view = Lan::view;
    const int32_t slot = Lan::add("Ben", journey.now.place);
    uint16_t car = XL_NO_VEHICLE;
    int32_t carSlot = -1;
    uint32_t stateTime = 0;
    xl_player_state state = {};
    xl_vehicle_state carState = {};
    int32_t nextFrame = 0;
    int32_t nextTheirs = 0;
    struct Seen {
        int32_t at;
        Vec3 place;
    };
    std::vector<Seen> seen;
    Lan::moves = 0;
    for (int32_t i = 0; i < length; i++) {
        journey.step();
        net.step();
        if (i >= nextTheirs) { /* their game, which does not take the same time for each picture */
            nextTheirs = i + 29 + static_cast<int32_t>(dice(9));
            const Mover &at = journey.now;
            const Vec3 velocity = at.velocity();
            stateTime = static_cast<uint32_t>(i) + 5000;
            state = {};
            state.health = 100;
            state.position = {at.place.x, at.place.y, at.place.z};
            state.velocity = {velocity.x, velocity.y, 0.0F};
            state.heading = std::remainder(at.heading, 2.0F * pi);
            state.vehicle = isOnFoot ? uint16_t{XL_NO_VEHICLE} : car;
            state.seat = -1;
            carState = {};
            carState.position = state.position;
            carState.velocity = state.velocity;
            carState.rotation = {0.0F, 0.0F, std::sin(at.heading / 2.0F), std::cos(at.heading / 2.0F)};
            carState.spin.z = at.bend;
            carState.health = 100;
        }
        if (i % 11 == 0) {
            if (them.status == XL_JOINED) {
                if (!isOnFoot && car == XL_NO_VEHICLE) {
                    xl_build build = {};
                    build.model = redCar;
                    car = xl_client_add_vehicle(&them, &build);
                }
                xl_client_set_state(&them, &state, stateTime);
                if (!isOnFoot) {
                    xl_client_set_vehicle(&them, car, &carState, stateTime);
                }
            }
            net.look(1);
        }
        if (i % 10 == 0) {
            net.look(0);
            if (us.status == XL_JOINED) {
                xl_player_state own = {};
                own.position = state.position;
                xl_client_set_state(&us, &own, static_cast<uint32_t>(i));
            }
            online::PlayerNow &shown = view.players[slot];
            shown.hasState = isOnFoot && xl_player_now(&us, them.me, net.now, &shown.state) != 0;
            shown.state.vehicle = XL_NO_VEHICLE; /* the car is looked at by itself */
            const xl_vehicle *const copy = isOnFoot ? nullptr : xl_client_vehicle(&us, car);
            if (copy != nullptr) {
                if (carSlot < 0) {
                    carSlot = Lan::addCar(car, static_cast<uint8_t>(slot), journey.now.place, redCar);
                }
                online::VehicleNow &carNow = view.vehicles[carSlot];
                carNow.hasState = xl_vehicle_now(&us, copy, net.now, &carNow.state) != 0;
            }
            OnlineBox &box = Lan::box();
            box.beat++;
            box.status.write(Lan::status);
            box.view.write({.time = coreStart + (static_cast<uint64_t>(i) * second), .view = view});
        }
        if (i >= nextFrame) {
            nextFrame = i + 33 + (i % 3 == 0 ? 1 : 0);
            constexpr Vec3 beside = {.x = 15.0F};
            Street::placePlayer(journey.now.place + beside); /* only what is near is there */
            Lan::frameAt(coreStart + (static_cast<uint64_t>(i) * second));
            const Entity one = isOnFoot ? Street::Entities::entity(0) : Entity(lan::cars.find(car));
            if (i == start) {
                Lan::moves = 0;
            }
            if (i > start && one) {
                seen.push_back({.at = i, .place = one.position()});
            }
        }
    }
    /* How far behind it is on the whole, and then each step against theirs at that time. */
    const auto theirs = [&journey](int32_t at) -> const Mover & {
        return journey
            .past[static_cast<size_t>(std::clamp<int32_t>(at, 0, static_cast<int32_t>(journey.past.size()) - 1))];
    };
    int32_t behind = 0;
    float best = 1e18F;
    for (int32_t late = 0; late < 700; late += 5) {
        float all = 0.0F;
        for (const Seen &each : seen) {
            all += theirs(each.at - late).place.distance(each.place);
        }
        if (all < best) {
            best = all;
            behind = late;
        }
    }
    Look look = {.behind = static_cast<float>(behind), .placed = Lan::moves};
    std::vector<float> off;
    const float skip = isOnFoot ? 0.08F : 0.12F; /* nobody gets faster or slower by that in one picture */
    for (size_t i = 2; i < seen.size(); i++) {
        const Mover &now = theirs(seen[i].at - behind);
        const Vec3 step = seen[i].place - seen[i - 1].place;
        const float more = (step - (seen[i - 1].place - seen[i - 2].place)).length();
        look.skips += more > skip ? 1 : 0;
        look.backwards += now.speed > 0.5F && step.dot(now.velocity().normalized()) < -0.02F ? 1 : 0;
        look.worstSkip = std::max(look.worstSkip, more);
        off.push_back(now.place.distance(seen[i].place));
    }
    if (!off.empty()) {
        std::sort(off.begin(), off.end());
        look.off = off[off.size() * 99 / 100];
    }
    return look;
}

} // namespace

/* Without the slowly melting slips and the steady push there were 24 to 61 skips in a minute. */
TEST(nobodyOnFootSkips) {
    for (const Way &way : ways) {
        const Look look = watch(way, true);
        CHECK(look.skips <= 3);
        CHECK(look.worstSkip < 0.15F);
        CHECK(look.backwards <= 1);
        CHECK(look.behind < 350.0F);
        CHECK(look.off < 0.8F);
        CHECK(look.placed <= 1); /* for the first time */
    }
}

TEST(noCarSkips) {
    for (const Way &way : ways) {
        const Look look = watch(way, false);
        CHECK(look.skips <= 1);
        CHECK(look.worstSkip < 0.15F);
        CHECK(look.backwards == 0);
        CHECK(look.behind < 150.0F);
        CHECK(look.off < 0.8F);
        CHECK(look.placed <= 1);
    }
}
