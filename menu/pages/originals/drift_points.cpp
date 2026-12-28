#include "common/real_time.hpp"
#include "originals/originals.hpp"

using namespace ol;
using namespace originals;

namespace driftPoints {

bool isOn;
int32_t best;

namespace {

constexpr int32_t mostFactor = 5;

float points;   /* of the drift now */
float slid;     /* seconds of it */
float straight; /* seconds since the car last slid */
float speedBefore;
int32_t last;
float shownFor;
bool isRecord;
bool isCrash;

/* Between where the car points and where it goes, in degrees. */
float slideAngle(const Vec3 &forward, const Vec3 &velocity) {
    const float turn = withinTurn(headingOf(forward.x, forward.y) - headingOf(velocity.x, velocity.y));
    return (turn > pi ? fullTurn - turn : turn) / degree;
}

int32_t factor() {
    constexpr float seconds = 2.5F; /* for one more */
    const int32_t steps = 1 + static_cast<int32_t>(slid / seconds);
    return steps < mostFactor ? steps : mostFactor;
}

void end(bool crashed) {
    constexpr float fewest = 50.0F;
    if (points >= fewest) {
        isCrash = crashed;
        last = crashed ? 0 : static_cast<int32_t>(points);
        isRecord = last > best;
        best = isRecord ? last : best;
        shownFor = 2.5F;
    }
    points = 0.0F;
    slid = 0.0F;
}

void slide(const Vehicle &car, float passed) {
    constexpr float slowest = 8.0F; /* metres per second */
    constexpr float fromAngle = 12.0F;
    constexpr float toAngle = 100.0F; /* more is driving backwards */
    constexpr float highest = 3.0F;   /* metres above the ground */
    constexpr float patience = 1.3F;  /* seconds between two slides of one drift */
    constexpr float crash = 9.0F;     /* metres per second lost in one frame */
    constexpr float worth = 0.12F;
    const Vec3 velocity = car.velocity().horizontal();
    const float speed = velocity.length();
    const float angle = slideAngle(car.forward(), velocity);
    const bool isCrashed = speedBefore - speed > crash;
    speedBefore = speed;
    if (isCrashed) {
        end(true);
        return;
    }
    if (speed > slowest && angle > fromAngle && angle < toAngle && car.height() < highest) {
        slid += passed;
        straight = 0.0F;
        points += angle * speed * passed * worth * static_cast<float>(factor());
        shownFor = 0.0F;
    } else if (points > 0.0F) {
        straight += passed;
        if (straight > patience) {
            end(false);
        }
    }
}

void draw(float passed) {
    char big[24];
    char rest[48];
    TextWriter bigText(big);
    TextWriter restText(rest);
    if (points >= 1.0F) {
        writePoints(bigText, static_cast<int32_t>(points));
        restText.append("   x", factor(), "   DRIFT");
        showLine(big, white, rest);
        return;
    }
    if (shownFor <= 0.0F) {
        return;
    }
    shownFor -= passed;
    if (isCrash) {
        showLine("CRASHED", red, "   No points");
        return;
    }
    writePoints(bigText, last);
    restText.append(isRecord ? "   NEW RECORD" : "   POINTS   BEST ");
    if (!isRecord) {
        writePoints(restText, best);
    }
    showLine(big, isRecord ? gold : green, rest);
}

void frame() {
    static RealTime realTime;
    const float passed = realTime.passed();
    if (!isOn) {
        return;
    }
    const Vehicle car = Player::current().vehicle();
    if (car && isRoadVehicle(car)) {
        slide(car, passed);
    } else {
        end(false);
        speedBefore = 0.0F;
    }
    draw(passed);
}

constexpr Setting settings[] = {
    {"drift_points", isOn, false},
    {"drift_points_best", best, recordRange},
};

} // namespace

void restart() {
    points = 0.0F;
    slid = 0.0F;
    shownFor = 0.0F;
}

} // namespace driftPoints

const Feature driftPointsFeature = {.settings = driftPoints::settings, .frame = driftPoints::frame};
