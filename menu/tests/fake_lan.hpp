#pragma once

#include "fake_street.hpp"

#include "core/host.hpp"
#include "online/axes.hpp"

#include <cmath>
#include <map>
#include <string>
#include <vector>

/*
 * A pretend loader that plays with others, and a pretend street on which things move:
 *
 *     FakeLan::use();
 *     const int32_t anna = FakeLan::add("Anna", {.x = 10.0F});
 *     FakeLan::frames(30);
 */
class FakeLan {
  public:
    using Street = FakeStreet;
    using Act = ol::OnlineBox::Act;

    static constexpr float second = 1.0F;
    static constexpr float step = 1.0F / 30.0F;
    static constexpr float legStrength = 20.0F; /* metres per second, in each second */
    static constexpr uint8_t me = 0;
    static constexpr uint64_t human = ol::hashOf("player_story000_01");

    /* What is known about how something moves. */
    struct Body {
        ol::Vec3 velocity;
        ol::Vec3 spin;
        ol::Vec3 goal;
        ol::Vec3 legs;     /* metres per second, by which they walk right now */
        float pace = 0.0F; /* the same that they want, or 0 without a goal */
        float rate = 1.0F; /* by which they are quicker */
        int32_t health = 200;
        bool isVisible = true;
        bool isInvincible = false;
    };

    static void use() {
        using ol::test::put;
        Street::use();
        Street::Entities::listAs(ol::EntityKind::Person);
        Street::addModel(human);
        bodies.clear();
        status = {.state = ol::online::State::Offline};
        view = {};
        orders.clear();
        walks = 0;
        moves = 0;
        put(
            ol::natives::entityVelocity, +[](ol::NativeContext *context) {
                std::memcpy(context->result, &bodies[context->args[0].u].velocity, sizeof(ol::Vec3));
            });
        put(
            ol::natives::entitySetVelocity, +[](ol::NativeContext *context) {
                std::memcpy(&bodies[context->args[0].u].velocity, &context->args[2], sizeof(ol::Vec3));
            });
        put(
            ol::natives::entitySpin, +[](ol::NativeContext *context) {
                std::memcpy(&bodies[context->args[0].u].spin, &context->args[2], sizeof(ol::Vec3));
            });
        put(
            ol::natives::entityMove, +[](ol::NativeContext *context) {
                ol::Vec3 place;
                std::memcpy(&place, &context->args[2], sizeof place);
                moves++;
                if (isSlot(context->args[0].u)) {
                    Street::place(slotOf(context->args[0].u), place);
                }
            });
        put(
            menu::natives::entitySetHeading, +[](ol::NativeContext *context) {
                if (isSlot(context->args[0].u)) {
                    turn(slotOf(context->args[0].u), context->args[2].f * ol::degree);
                }
            });
        put(
            ol::natives::pedWalkTo, +[](ol::NativeContext *context) {
                constexpr float speeds[] = {0.0F, 1.5F, 3.7F, 6.4F};
                Body &body = bodies[context->args[0].u];
                std::memcpy(&body.goal, &context->args[2], sizeof body.goal);
                body.pace = speeds[static_cast<int32_t>(context->args[4].f)];
                walks++;
            });
        put(
            menu::natives::pedMoveRate,
            +[](ol::NativeContext *context) { bodies[context->args[0].u].rate = context->args[2].f; });
        put(ol::natives::pedStopTasks, +[](ol::NativeContext *context) { bodies[context->args[0].u].pace = 0.0F; });
        put(
            ol::natives::entityHealth,
            +[](ol::NativeContext *context) { context->result[0].i = bodies[context->args[0].u].health; });
        put(
            ol::natives::entitySetHealth,
            +[](ol::NativeContext *context) { bodies[context->args[0].u].health = context->args[2].i; });
        put(ol::natives::pedMaxHealth, +[](ol::NativeContext *context) { context->result[0].i = 200; });
        put(ol::natives::pedResurrect, +[](ol::NativeContext *context) { bodies[context->args[0].u].health = 200; });
        put(
            ol::natives::entityVisible,
            +[](ol::NativeContext *context) { bodies[context->args[0].u].isVisible = context->args[2].u != 0; });
        put(
            ol::natives::entityInvincible,
            +[](ol::NativeContext *context) { bodies[context->args[0].u].isInvincible = context->args[2].u != 0; });
    }

    /* This player is in the game of somebody else, or has one. */
    static void join(bool isHost = false) {
        const uint32_t endings = status.endings;
        status = {.state = ol::online::State::Joined, .isHost = isHost, .isPvp = true, .me = me, .leader = me};
        status.endings = endings;
        status.level = isHost ? XL_OWNER : XL_GUEST;
        for (int i = 0; i < XL_RULES; i++) {
            status.rules[i] = xl_rule_about(i)->normal;
        }
        ol::copyText(status.game, "Test game");
    }

    /* It is over, or joining did not work. */
    static void end(xl_reason reason) {
        const uint32_t before = status.endings;
        status = {.state = ol::online::State::Offline, .reason = reason, .endings = before + 1};
    }

    static int32_t add(const char *name, const ol::Vec3 &position, uint64_t model = human) {
        for (int32_t i = 0; i < XL_MOST_PLAYERS; i++) {
            ol::online::PlayerNow &player = view.players[i];
            if (i == me || player.isHere) {
                continue;
            }
            player = {.isHere = true, .hasState = true};
            player.state.position = {position.x, position.y, position.z};
            player.state.health = 100;
            ol::online::PlayerInfo info;
            ol::copyText(info.name, name);
            ol::copyText(info.menu, "Test menu");
            info.lookVersion = 1;
            info.look.model = model;
            box().players[i].write(info);
            player.info = box().players[i].version();
            return i;
        }
        return -1;
    }

    static int32_t addCar(uint16_t id, uint8_t owner, const ol::Vec3 &position, uint64_t model) {
        for (int32_t i = 0; i < XL_MOST_VEHICLES; i++) {
            ol::online::VehicleNow &car = view.vehicles[i];
            if (car.id != XL_NO_VEHICLE) {
                continue;
            }
            ol::online::VehicleInfo info;
            info.buildVersion = 1;
            info.build.model = model;
            box().vehicles[i].write(info);
            car = {.id = id, .owner = owner, .hasState = true, .info = box().vehicles[i].version()};
            car.state.position = {position.x, position.y, position.z};
            car.state.rotation.w = 1.0F;
            car.state.health = 100;
            return i;
        }
        return -1;
    }

    /* A frame in which something else fills the box. */
    static void frameAt(uint64_t clock) {
        ol::test::game.clock = clock;
        ol::test::frame();
        moveAll();
    }

    /* One frame: others move on, then the menu, then the world. */
    static void frame(uint32_t buttons = 0) {
        for (ol::online::PlayerNow &player : view.players) {
            advance(player.state.position, player.state.velocity);
        }
        for (ol::online::VehicleNow &car : view.vehicles) {
            advance(car.state.position, car.state.velocity);
        }
        ol::OnlineBox &all = box();
        ol::test::game.clock += static_cast<uint64_t>(step * 1'000'000.0F);
        all.beat++;
        all.status.write(status);
        all.view.write({.time = ol::test::game.clock, .view = view});
        ol::test::frame(buttons);
        takeOrders();
        moveAll();
    }

    static void frames(int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            frame();
        }
    }

    static void tell(const xl_event &event) { box().events.put(event); }

    /* What the menu asked for, and nothing twice. */
    static std::vector<ol::OnlineBox::Order> take(Act act) {
        std::vector<ol::OnlineBox::Order> found;
        std::erase_if(orders, [&found, act](const ol::OnlineBox::Order &order) {
            if (order.act == act) {
                found.push_back(order);
            }
            return order.act == act;
        });
        return found;
    }

    static ol::OnlineBox &box() { return ol::test::game.host.shared->online; }
    static Body &bodyOf(const ol::Entity &entity) { return bodies[entity.handle().lo]; }

    static inline ol::online::Status status;
    static inline ol::online::View view;
    static inline int32_t walks; /* how often somebody was told to go somewhere */
    static inline int32_t moves; /* how often something was put somewhere */

  private:
    static bool isSlot(uint64_t handle) {
        return handle >= Street::Entities::firstHandle &&
               handle < Street::Entities::firstHandle + static_cast<uint64_t>(Street::size);
    }

    static int32_t slotOf(uint64_t handle) { return static_cast<int32_t>(handle - Street::Entities::firstHandle); }

    static void advance(xl_vector &place, const xl_vector &velocity) {
        place.x += velocity.x * step;
        place.y += velocity.y * step;
        place.z += velocity.z * step;
    }

    static void turn(int32_t slot, float heading) {
        Street::Entities::set(slot, 0x40, ol::Vec3{.x = std::cos(heading), .y = std::sin(heading)});
        Street::Entities::set(slot, 0x50, ol::Vec3{.x = -std::sin(heading), .y = std::cos(heading)});
    }

    static ol::Vec3 turned(const ol::Vec3 &v, const ol::Vec3 &spin) {
        return ol::Vec3{.x = v.x + (((spin.y * v.z) - (spin.z * v.y)) * step),
                        .y = v.y + (((spin.z * v.x) - (spin.x * v.z)) * step),
                        .z = v.z + (((spin.x * v.y) - (spin.y * v.x)) * step)}
            .normalized();
    }

    static void takeOrders() {
        ol::OnlineBox::Order order;
        while (box().orders.take(order)) {
            orders.push_back(order);
        }
    }

    static void moveAll() {
        for (int32_t slot = 0; slot < Street::next; slot++) {
            const ol::Entity entity = Street::Entities::entity(slot);
            if (!entity) {
                continue;
            }
            Body &body = bodyOf(entity);
            const ol::Vec3 place = entity.position();
            if (body.pace > 0.0F) {
                const ol::Vec3 way = (body.goal - place).horizontal();
                const ol::Vec3 pushed = body.velocity;
                const ol::Vec3 own = way.normalized() * (way.length() > 0.3F ? body.pace * body.rate : 0.0F);
                const ol::Vec3 change = own - body.legs;
                const float most = legStrength * step;
                body.legs = change.length() > most ? body.legs + (change.normalized() * most) : own;
                const ol::Vec3 velocity = pushed.length() > 0.0F ? pushed : body.legs;
                body.legs = velocity;
                Street::place(slot, place + (velocity * step));
                body.velocity = {};
                continue;
            }
            Street::place(slot, place + (body.velocity * step));
            if (body.spin.length() > 0.0F) {
                Street::Entities::set(slot, 0x40, turned(entity.right(), body.spin));
                Street::Entities::set(slot, 0x50, turned(entity.forward(), body.spin));
            }
        }
    }

    static inline std::map<uint64_t, Body> bodies;
    static inline std::vector<ol::OnlineBox::Order> orders;
};
