#include "world/disasters.hpp"

#include "common/map_mark.hpp"
#include "world/pulled_objects.hpp"

using namespace ol;

namespace {

void stopAll() {
    if (hurricane::isOn) {
        hurricane::isOn = false;
        hurricane::changed();
    }
    tornado::isOn = false;
    tornado::endAll();
    earthquake::keepsComing = false;
    earthquake::stop();
    showHelp("It is over. Flood water sinks in a moment.");
}

constexpr auto shakeNeeds = listOf<menu::natives::cameraShake, menu::natives::cameraStopShake>;
constexpr const OffsetId *tornadoNeeds = needs<pulledObjectNeeds, particleNeeds, mapMarkNeeds, natives::explosion>;
constexpr const OffsetId *quakeNeeds =
    needs<pulledObjectNeeds, natives::explosion, natives::entityHeight, menu::natives::pedCower, shakeNeeds>;
constexpr const OffsetId *hurricaneNeeds = needs<pulledObjectNeeds, World::weatherNeeds, menu::natives::waterHeight,
                                                 menu::natives::windSet, menu::natives::lightning>;

constexpr Item items[] = {
    Section("Tornado"),
    Toggle("Tornado", tornado::isOn)
        .needs(tornadoNeeds)
        .about("Comes from about 150 m away and is marked on your map; when it is gone, the next one forms"),
    Number("Tornado strength", tornado::strength, tornado::strengthRange),
    Number("How many", tornado::many, tornado::manyRange),
    Toggle("It comes after me", tornado::follows).about("Otherwise it only passes near you"),
    Toggle("It can take me too", tornado::takesPlayer).about("You or the car you sit in"),
    Section("Earthquake"),
    Action("Start an earthquake", earthquake::start)
        .icon(icons::bolt)
        .needs(quakeNeeds)
        .about("The ground shakes, cars jump, people fall, and two weaker ones follow"),
    Number("Magnitude", earthquake::size, earthquake::sizeRange),
    Toggle("They keep coming", earthquake::keepsComing).needs(quakeNeeds).about("A new one after each quiet minute"),
    Toggle("The lights go out", earthquake::cutsPower).about("From magnitude 6 on, for up to 45 seconds"),
    Toggle("Fires and explosions", earthquake::startsFires).about("From magnitude 6 on, never right beside you"),
    Section("Hurricane"),
    Toggle("Hurricane", hurricane::isOn)
        .icon(icons::umbrella)
        .needs(hurricaneNeeds)
        .onChange(hurricane::changed)
        .about("Strong gusts, lightning, power cuts and rising water; off lets the water sink again"),
    Number("The water rises by", hurricane::flood, hurricane::floodRange, " m")
        .about("It floods the coast and canals first; some dry land stays dry"),
    Toggle("Tornadoes in it", hurricane::hasTornadoes).needs(tornadoNeeds).about("One about every minute"),
    Section("Enough"),
    Action("Stop all disasters", stopAll).icon(icons::cross),
};

} // namespace

const Page disastersPage = {.title = "Natural disasters", .items = items};
