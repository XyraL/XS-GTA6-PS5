#include "common/map_mark.hpp"
#include "common/real_time.hpp"
#include "common/screen_box.hpp"
#include "misc/photo.hpp"
#include "originals/originals.hpp"

using namespace ol;
using namespace originals;

namespace repoMan {

bool isOn;
int32_t wage;
int32_t best;
const IntRange wageRange = {.min = 100, .max = 5000, .step = 100, .initial = 500};

namespace {

constexpr float awayFrom = 250.0F; /* metres, from where the car was */
constexpr int32_t mostFactor = 5;

Vehicle target;
Vec3 start; /* where the player got in */
bool isStolen;
float left;       /* seconds */
float untilNext;  /* seconds until the menu looks for another car */
int32_t inARow;
MapMark mark;

/* One of the cars that are neither too near nor too far, each as likely. */
Vehicle findTarget() {
    constexpr float nearest = 45.0F;
    constexpr float farthest = 220.0F;
    static Vehicle chosen;
    static int32_t found;
    chosen = {};
    found = 0;
    eachNear(EntityKind::Vehicle, farthest, [](const Entity &entity) {
        const Vehicle vehicle = entity.asVehicle();
        const bool fits = vehicle.isStreetLife() && isRoadVehicle(vehicle) &&
                          vehicle.distanceTo(Player::current()) > nearest;
        if (fits && randomBelow(++found) == 0) {
            chosen = vehicle;
        }
    });
    return chosen;
}

void next(float seconds) {
    target = {};
    isStolen = false;
    untilNext = seconds;
    mark.hide();
}

void look(float passed) {
    constexpr float patience = 180.0F;
    constexpr float again = 4.0F;
    untilNext -= passed;
    if (untilNext > 0.0F) {
        return;
    }
    target = findTarget();
    if (!target) {
        untilNext = again;
        return;
    }
    left = patience;
}

void delivered() {
    inARow++;
    best = inARow > best ? inARow : best;
    pay(wage * (inARow < mostFactor ? inARow : mostFactor));
    constexpr float pause = 6.0F;
    next(pause);
}

void failed(const char *why) {
    constexpr float pause = 6.0F;
    showHelp(why);
    inARow = 0;
    next(pause);
}

/* A line above the car that is easy to see from far away. */
void drawTarget() {
    constexpr Vec3 low = {.z = 2.0F};
    constexpr Vec3 high = {.z = 6.0F};
    constexpr float line = 8.0F;
    constexpr float dot = 22.0F;
    ScreenPoint from;
    ScreenPoint to;
    const Vec3 place = target.position();
    if (!photoMode && areKnown(needs<screenBoxNeeds>) && findPoint(place + low, from) && findPoint(place + high, to)) {
        drawLine(from, to, gold, line);
        drawDot(from, dot, gold);
    }
}

void hunt(float passed) {
    constexpr uint32_t markFrames = 20;
    const Player player = Player::current();
    if (!target) {
        next(0.0F); /* the game took it away, which is nobody's fault */
        return;
    }
    left -= passed;
    if (left <= 0.0F) {
        failed("Too slow. Somebody else got the car.");
        return;
    }
    const bool isInside = player.vehicle() == target;
    if (isInside && !isStolen) {
        isStolen = true;
        start = target.position();
    }
    const float way = isStolen ? awayFrom - target.position().distance(start) : target.distanceTo(player);
    if (isStolen && isInside && way <= 0.0F) {
        delivered();
        return;
    }
    if (!isInside) {
        drawTarget();
        if (frameNumber() % markFrames == 0 && areKnown(needs<mapMarkNeeds>)) {
            mark.show(target.position());
        }
    } else {
        mark.hide();
    }
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(target.model()));
    char rest[96];
    TextWriter out(rest);
    out.append("   ", isInside ? "Get it out of here: " : "Steal it: ", static_cast<int32_t>(way > 0.0F ? way : 0.0F),
               " m   ");
    writeClock(out, static_cast<int32_t>(left));
    if (inARow > 0) {
        out.append("   x", inARow < mostFactor ? inARow + 1 : mostFactor);
    }
    showLine(info ? nameOf(*info) : "REPO MAN", gold, rest);
}

void frame() {
    static RealTime realTime;
    const float passed = realTime.passed();
    if (!isOn) {
        if (target) {
            next(0.0F);
        }
        return;
    }
    if (target) {
        hunt(passed);
    } else {
        look(passed);
    }
}

constexpr Setting settings[] = {
    {"repo_man_wage", wage, wageRange},
    {"repo_man_best", best, recordRange},
};

} // namespace

void restart() {
    inARow = 0;
    next(0.0F);
}

} // namespace repoMan

const Feature repoManFeature = {.settings = repoMan::settings, .frame = repoMan::frame};
