#include "check.hpp"

#include "ol_loader/online.hpp"

#include <cmath>
#include <memory>
#include <unistd.h>

using namespace ol;
using namespace ol::loader;

namespace {

constexpr uint16_t testPort = XL_PORT + 19;
constexpr xl_router_places nowhere = {.own = {{127, 0, 0, 1}, 0}, .search = {{127, 0, 0, 1}, 9}, .gateways = {}};

/* A console whose threads for sound are this test. */
struct Console {
    void step() {
        box->clock = xl_clock() * 1000;
        OnlineBox::Me me = {.time = box->clock, .state = {}};
        me.state.position = {x, 0.0F, 5.0F};
        me.state.vehicle = XL_NO_VEHICLE;
        me.state.health = 100;
        box->me.write(me);
        options.ears = me.state.position;
        box->voice.options.write(options);
        online.poll();
        for (xl_event event; box->events.take(event);) {
        }
    }

    /* Ten milliseconds of a voice, or of silence. */
    void speak(bool isLoud) {
        constexpr uint32_t samples = 160;
        constexpr float loud = 6000.0F;
        for (uint32_t i = 0; i < samples; i++) {
            const auto wave = static_cast<int16_t>(std::sin(static_cast<float>(spoken++) * 0.15F) * loud);
            box->voice.heard[box->voice.samplesHeard++ % VoiceBox::heardSize] = isLoud ? wave : int16_t{0};
        }
    }

    /* How loud the next ten milliseconds are. */
    void listen() {
        constexpr uint32_t frames = 480;
        VoiceBox &voice = box->voice;
        voice.speakers = static_cast<uint32_t>(online::Device::Works);
        CHECK(voice.framesMixed - voice.framesPlayed <= VoiceBox::mixedSize);
        for (uint32_t i = 0; i < frames && voice.framesPlayed != voice.framesMixed; i++) {
            const SoundFrame frame = voice.mixed[voice.framesPlayed++ % VoiceBox::mixedSize];
            left += std::abs(static_cast<float>(frame.left));
            right += std::abs(static_cast<float>(frame.right));
        }
    }

    void order(OnlineBox::Order order) const { CHECK(box->orders.put(order)); }

    [[nodiscard]] online::Status status() const {
        online::Status now;
        CHECK(box->status.read(now));
        return now;
    }

    [[nodiscard]] VoiceBox::Talking talking() const {
        VoiceBox::Talking now;
        CHECK(box->voice.talking.read(now));
        return now;
    }

    float x = 0.0F;
    float left = 0.0F;
    float right = 0.0F;
    uint32_t spoken = 0;
    online::VoiceOptions options = {.isOn = true};
    std::unique_ptr<OnlineBox> box = std::make_unique<OnlineBox>();
    Online online{Process(1), reinterpret_cast<uint64_t>(box.get()), "Vexx", testPort, {}, &nowhere};
};

void run(Console &a, Console &b, int steps, bool isLoud) {
    a.left = a.right = b.left = b.right = 0.0F;
    for (int i = 0; i < steps; i++) {
        a.speak(isLoud);
        b.speak(false);
        a.step();
        b.step();
        a.listen();
        b.listen();
        usleep(10'000);
    }
}

} // namespace

TEST(voicesGoToThoseWhoAreNear) {
    Console host;
    Console guest;
    guest.x = 10.0F;
    host.order({.act = OnlineBox::Act::Host, .number = 8, .other = 1});
    run(host, guest, 20, false);
    guest.order({.act = OnlineBox::Act::Join, .address = {{127, 0, 0, 1}, testPort}});
    run(host, guest, 60, false);
    CHECK(guest.status().state == online::State::Joined && host.status().level == XL_OWNER);
    CHECK(guest.status().level == XL_GUEST && guest.talking().players == 0);

    /* The one who speaks stands in the west, and the other one looks to the north. */
    run(host, guest, 60, true);
    CHECK(host.talking().isSending == 1 && guest.talking().isSending == 0);
    CHECK(guest.talking().players == 1U && host.talking().players == 0);
    CHECK(guest.left > guest.right * 1.5F && guest.right > 10000.0F);
    CHECK(host.left == 0.0F);

    guest.options.muted = 1;
    run(host, guest, 20, true);
    run(host, guest, 20, true);
    CHECK(guest.left == 0.0F && guest.talking().players == 0);
    guest.options.muted = 0;
    guest.x = 80.0F;
    run(host, guest, 30, true);
    run(host, guest, 30, true);
    CHECK(guest.left == 0.0F);

    /* The radio goes farther. */
    host.options.channel = guest.options.channel = 3;
    host.options.isByRadio = true;
    run(host, guest, 60, true);
    CHECK(guest.left > 10000.0F && guest.left == guest.right);
    host.options.isByRadio = false;

    /* And so does a host who wants it. */
    host.order(
        {.act = OnlineBox::Act::Command, .player = XL_RULE_VOICE, .number = XL_COMMAND_RULE, .other = XL_EVERYBODY});
    run(host, guest, 60, true);
    CHECK(guest.status().rules[XL_RULE_VOICE] == XL_EVERYBODY && guest.left > 10000.0F);
}

TEST(aVoiceCanBeTriedAlone) {
    Console console;
    Console other;
    console.options.hearsSelf = true;
    run(console, other, 50, true);
    CHECK(console.left > 10000.0F && console.talking().isSending == 1);
    console.options.isOn = false;
    run(console, other, 10, true);
    CHECK(console.box->voice.searchesDone == 0);
    console.box->voice.searches = 1;
    run(console, other, 1, true);
    CHECK(console.box->voice.searchesDone == 1);
    for (const uint64_t function : console.box->voice.functions) {
        CHECK(function != 0);
    }
}
