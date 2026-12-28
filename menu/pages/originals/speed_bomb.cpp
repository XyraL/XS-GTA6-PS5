#include "common/real_time.hpp"
#include "originals/originals.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;
using namespace originals;

namespace speedBomb {

bool isOn;
int32_t limit;
int32_t fuse;
int32_t best;
const IntRange limitRange = {.min = 30, .max = 250, .step = 10, .initial = 80};
const IntRange fuseRange = {.min = 1, .max = 15, .step = 1, .initial = 4};

namespace {

enum class State : uint8_t { Waiting, Armed, Over };

State state;
Vehicle car;    /* with the bomb */
float lasted;   /* seconds since it is armed */
float left;     /* seconds until it goes off */
float shownFor; /* the result */
bool isRecord;

void explodeNow() {
    car.explode();
    const auto seconds = static_cast<int32_t>(lasted);
    isRecord = seconds > best;
    best = isRecord ? seconds : best;
    state = State::Over;
    shownFor = 6.0F;
    isOn = false;
}

void wait() {
    const Vehicle vehicle = Player::current().vehicle();
    if (!vehicle) {
        showLine("SPEED BOMB", gold, "   Get in a vehicle");
    } else if (vehicle.speed() * kmh < static_cast<float>(limit)) {
        char rest[48];
        TextWriter(rest).append("   Drive ", limit, " km/h to arm it");
        showLine("SPEED BOMB", gold, rest);
    } else {
        car = vehicle;
        lasted = 0.0F;
        left = static_cast<float>(fuse);
        state = State::Armed;
    }
}

/* Too slow, or out of the car: the time runs. It comes back while the car is fast enough. */
void drive(float passed) {
    const bool isInside = Player::current().vehicle() == car;
    const float speed = car.speed() * kmh;
    if (!car) { /* the game took it away */
        restart();
        return;
    }
    lasted += passed;
    if (!isInside || speed < static_cast<float>(limit)) {
        left -= passed;
    } else if (left += passed * 0.5F; left > static_cast<float>(fuse)) {
        left = static_cast<float>(fuse);
    }
    if (left <= 0.0F) {
        explodeNow();
        return;
    }
    char big[32];
    char rest[64];
    TextWriter bigText(big);
    TextWriter restText(rest);
    if (!isInside) {
        bigText.append("GET BACK IN  ").appendFixed(left, 1);
    } else if (speed < static_cast<float>(limit)) {
        bigText.append("FASTER!  ").appendFixed(left, 1);
    } else {
        bigText.append(static_cast<int32_t>(speed), " km/h");
    }
    restText.append("   ");
    writeClock(restText, static_cast<int32_t>(lasted));
    if (best > 0) {
        restText.append("   BEST ");
        writeClock(restText, best);
    }
    showLine(big, !isInside || speed < static_cast<float>(limit) ? red : white, rest);
}

void showResult(float passed) {
    shownFor -= passed;
    if (shownFor <= 0.0F) {
        return;
    }
    char rest[48];
    TextWriter out(rest);
    out.append("   You lasted ");
    writeClock(out, static_cast<int32_t>(lasted));
    showLine(isRecord ? "NEW RECORD" : "BOOM", isRecord ? gold : red, rest);
}

void frame() {
    static RealTime realTime;
    const float passed = realTime.passed();
    if (state == State::Over && !isOn) {
        showResult(passed);
    } else if (!isOn) {
        state = State::Waiting;
    } else if (state == State::Armed) {
        drive(passed);
    } else {
        wait();
    }
}

constexpr Setting settings[] = {
    {"speed_bomb_limit", limit, limitRange},
    {"speed_bomb_fuse", fuse, fuseRange},
    {"speed_bomb_best", best, recordRange},
};

} // namespace

void restart() {
    state = State::Waiting;
    car = {};
}

} // namespace speedBomb

const Feature speedBombFeature = {.settings = speedBomb::settings, .frame = speedBomb::frame};
