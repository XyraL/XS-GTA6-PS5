#include "common/real_time.hpp"
#include "originals/originals.hpp"
#include "stats/bags.hpp"

using namespace ol;

namespace moneyRain {

bool isOn;
int32_t amount;
const char *const amountNames[] = {"$100", "$500", "$1,000", "$5,000", "$10,000", nullptr};

namespace {

constexpr int32_t amounts[] = {100, 500, 1'000, 5'000, 10'000};
static_assert(count(amounts) == count(amountNames) - 1, "one name for each amount");

float left; /* seconds */
int32_t bagsLeft;

/* When there are enough bags already, it waits until the player picks some up. */
void frame() {
    constexpr float seconds = 1.5F;
    static RealTime realTime;
    left -= realTime.passed();
    if ((!isOn && bagsLeft <= 0) || left > 0.0F) {
        return;
    }
    left = seconds;
    if (bags::dropAround(amounts[amount]) && bagsLeft > 0) {
        bagsLeft--;
    }
}

constexpr Setting settings[] = {
    {"money_rain_amount", amount, amountNames, 1},
};

} // namespace

void start(int32_t bags) {
    bagsLeft = bags;
}

} // namespace moneyRain

const Feature moneyRainFeature = {.settings = moneyRain::settings, .frame = moneyRain::frame};
