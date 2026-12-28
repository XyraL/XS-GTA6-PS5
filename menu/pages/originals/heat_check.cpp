#include "common/real_time.hpp"
#include "originals/originals.hpp"

using namespace ol;
using namespace originals;

namespace heatCheck {

bool isOn;
int32_t stars;
int32_t wage;
int32_t best;
const IntRange starsRange = {.min = 1, .max = Player::mostStars, .step = 1, .initial = 5};
const char *const wageNames[] = {"Nothing", "$500", "$1,000", "$5,000", "$10,000", nullptr};

namespace {

constexpr int32_t wages[] = {0, 500, 1'000, 5'000, 10'000};
static_assert(count(wages) == count(wageNames) - 1, "one name for each amount");

bool isRunning;
bool isRecord;
float lasted;   /* seconds */
float sinceSet; /* seconds since the stars were looked at */
int32_t paidMinutes;
int32_t ignoredTimes; /* the stars were gone at once, as with Never wanted */
float shownFor;

void finish() {
    if (!isRunning) {
        return;
    }
    const auto seconds = static_cast<int32_t>(lasted);
    isRecord = seconds > best;
    best = isRecord ? seconds : best;
    isRunning = false;
    isOn = false;
    shownFor = 6.0F;
}

/* The game takes stars away while the police do not see the player. */
void keepStars(float passed) {
    constexpr float seconds = 1.0F;
    constexpr int32_t mostIgnored = 5;
    sinceSet += passed;
    if (sinceSet < seconds) {
        return;
    }
    sinceSet = 0.0F;
    const Player player = Player::current();
    if (player.wantedLevel() >= stars) {
        ignoredTimes = 0;
        return;
    }
    if (player.wantedLevel() == 0 && ++ignoredTimes > mostIgnored) {
        showHelp("Heat Check needs stars. Switch off Never wanted first.");
        isOn = false;
        isRunning = false;
        return;
    }
    player.setWantedLevel(stars);
}

void run(float passed) {
    constexpr float minute = 60.0F;
    if (!isRunning) {
        isRunning = true;
        lasted = 0.0F;
        paidMinutes = 0;
        ignoredTimes = 0;
        sinceSet = 1.0F;
    }
    lasted += passed;
    keepStars(passed);
    if (const auto minutes = static_cast<int32_t>(lasted / minute); minutes > paidMinutes) {
        paidMinutes = minutes;
        if (wages[wage] > 0 && areKnown(needs<Player::moneyNeeds>)) {
            pay(wages[wage]);
        }
    }
    char big[16];
    char rest[48];
    TextWriter bigText(big);
    TextWriter restText(rest);
    writeClock(bigText, static_cast<int32_t>(lasted));
    restText.append("   HEAT CHECK");
    if (best > 0) {
        restText.append("   BEST ");
        writeClock(restText, best);
    }
    showLine(big, static_cast<int32_t>(lasted) > best ? gold : white, rest);
}

void frame() {
    static RealTime realTime;
    const float passed = realTime.passed();
    if (isOn) {
        run(passed);
        return;
    }
    if (shownFor > 0.0F) {
        shownFor -= passed;
        char rest[48];
        TextWriter out(rest);
        out.append("   You lasted ");
        writeClock(out, static_cast<int32_t>(lasted));
        showLine(isRecord ? "NEW RECORD" : "HEAT CHECK", isRecord ? gold : white, rest);
    }
}

constexpr Setting settings[] = {
    {"heat_check_stars", stars, starsRange},
    {"heat_check_wage", wage, wageNames, 2},
    {"heat_check_best", best, recordRange},
};

constexpr Events events = {.playerDied = finish};

} // namespace

/* Stopping counts too, and the police go home. */
void changed() {
    if (!isOn && isRunning) {
        finish();
        Player::current().setWantedLevel(0);
    }
}

} // namespace heatCheck

const Feature heatCheckFeature = {
    .settings = heatCheck::settings, .frame = heatCheck::frame, .events = &heatCheck::events};
