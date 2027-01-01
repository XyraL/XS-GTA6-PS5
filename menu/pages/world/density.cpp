#include "world/density.hpp"

#include "common/performance.hpp"

using namespace ol;

int32_t trafficPercent = normalPercent;
int32_t peoplePercent = normalPercent;
bool packedStreets;
int32_t streetLimit = noStreetLimit;

namespace {

/*
 * The native for the traffic only makes it less, for one frame. For more, there is a number that the game multiplies
 * the wanted cars of each road by, which stays as it is. The game keeps to its limit for all of them by itself.
 */
void raiseTraffic(float factor) {
    const uintptr_t place = menu::addresses::trafficScale.get();
    if (memory::read<float>(place) != factor) {
        memory::write<float>(place, factor);
    }
}

int32_t lowered(int32_t percent, int32_t most) {
    const int32_t lowest = performanceMode && percent > most ? most : percent;
    return lowest > streetLimit ? streetLimit : lowest;
}

void updateTraffic() {
    const bool isPacked = packedStreets && streetLimit == noStreetLimit;
    const int32_t percent = isPacked ? trafficRange.max : lowered(trafficPercent, performanceTraffic);
    const float factor = static_cast<float>(percent) / 100.0F;
    if (factor < 1.0F) {
        menu::natives::trafficDensity.call(factor);
    }
    raiseTraffic(factor > 1.0F ? factor : 1.0F);
}

/*
 * In busy streets the game is always at its limit for people who just live there, so more of them takes a higher one.
 * There is room for 600 people in all: the rest is for missions, the police and those the menu makes.
 */
void limitPeople(int32_t percent) {
    constexpr uint64_t table = 0x20;
    constexpr uint64_t mostPeople = 0x5c;
    constexpr int32_t usual = 300;
    constexpr int32_t highest = usual * peopleRange.max / normalPercent;
    const uintptr_t place = memory::follow(menu::addresses::gameLimits.get(), table, mostPeople);
    const auto now = memory::read<int32_t>(place);
    const int32_t wanted = percent > normalPercent ? usual * percent / normalPercent : usual;
    const bool isOurs = now >= usual && now <= highest;
    if (isOurs && now != wanted) {
        memory::write<int32_t>(place, wanted);
    }
}

void updatePeople() {
    const int32_t percent = lowered(peoplePercent, performancePeople);
    limitPeople(percent);
    if (percent == normalPercent) {
        return;
    }
    const float factor = static_cast<float>(percent) / 100.0F;
    menu::natives::peopleDensity.call(factor);
    if (factor < 1.0F) {
        menu::natives::streetPeopleDensity.call(factor);
        menu::natives::scenarioDensity.call(factor);
    }
}

void frame() {
    static bool wasPacked;
    updateTraffic();
    updatePeople();
    if (packedStreets && !wasPacked) {
        fillStreets();
    }
    wasPacked = packedStreets;
}

constexpr Setting settings[] = {
    {"traffic_density", trafficPercent, trafficRange},
    {"people_density", peoplePercent, peopleRange},
};

} // namespace

void fillStreets() {
    menu::natives::peopleFill.call();
    menu::natives::trafficFill.call();
}

const Feature densityFeature = {.settings = settings, .frame = frame};
