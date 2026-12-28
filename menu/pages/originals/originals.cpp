#include "originals/originals.hpp"
#include "common/second_press.hpp"
#include "stats/bags.hpp"

using namespace ol;

namespace {

void writeSeconds(TextWriter &out, int32_t seconds) {
    if (seconds > 0) {
        originals::writeClock(out, seconds);
    } else {
        out.append("none yet");
    }
}

void resetRecords() {
    static SecondPress second;
    if (second.confirms("Press again to forget all your records.")) {
        speedBomb::best = 0;
        heatCheck::best = 0;
        driftPoints::best = 0;
        repoMan::best = 0;
    }
}

constexpr Item items[] = {
    Section("Speed Bomb"),
    Toggle("Speed Bomb", speedBomb::isOn)
        .icon(icons::bomb)
        .needs(needs<natives::vehicleExplode, natives::entityVelocity>)
        .onChange(speedBomb::restart)
        .about("Get your car up to speed and stay above it, or it blows up; so does getting out"),
    Number("Stay above (km/h)", speedBomb::limit, speedBomb::limitRange),
    Number("Time to speed up again (s)", speedBomb::fuse, speedBomb::fuseRange),

    Section("Heat Check"),
    Toggle("Heat Check", heatCheck::isOn)
        .icon(icons::star)
        .needs(needs<Player::wantedNeeds>)
        .onChange(heatCheck::changed)
        .about("The stars never go away. How long do you last?"),
    Number("Stars", heatCheck::stars, heatCheck::starsRange),
    Choice("Pay for each minute", heatCheck::wage, heatCheck::wageNames).needs(needs<Player::moneyNeeds>),

    Section("Drift Points"),
    Toggle("Drift Points", driftPoints::isOn)
        .icon(icons::carSport)
        .needs(needs<natives::entityVelocity>)
        .onChange(driftPoints::restart)
        .about("Counts while you slide, up to five times as much for a long one; a crash takes it all"),

    Section("Repo Man"),
    Toggle("Repo Man", repoMan::isOn)
        .icon(icons::carKey)
        .needs(needs<repoNeeds>)
        .onChange(repoMan::restart)
        .about("Find the marked car, steal it and get it 250 m away; the pay goes up with each one"),
    Number("First car pays ($)", repoMan::wage, repoMan::wageRange),

    Section("Ride Swap"),
    Toggle("Ride Swap", rideSwap::isOn)
        .icon(icons::carGear)
        .needs(needs<rideNeeds>)
        .onChange(rideSwap::restart)
        .about("Your car turns into another one as you drive; the old one is gone, so not your favourite"),
    Number("New car every (s)", rideSwap::every, rideSwap::everyRange).onChange(rideSwap::restart),

    Section("Midas Touch"),
    Toggle("Midas Touch", midas::isOn)
        .icon(icons::trophy)
        .needs(needs<Vehicle::partNeeds>)
        .onChange(midas::forget)
        .about("Every car you get into turns to gold"),
    Toggle("Cars near me too", midas::nearToo)
        .needs(needs<Vehicle::partNeeds, nearbyNeeds>)
        .about("With Midas Touch on"),
    Choice("Metal", midas::metal, midas::metalNames).onChange(midas::forget),

    Section("Money Rain"),
    Toggle("Money Rain", moneyRain::isOn)
        .icon(icons::moneyBox)
        .needs(needs<Player::moneyNeeds, bagNeeds>)
        .about("Bags of cash appear around you; walk over them, there are never more than eight"),
    Choice("In each bag", moneyRain::amount, moneyRain::amountNames),

    Section("My records"),
    Info("Speed Bomb", [](TextWriter &out) { writeSeconds(out, speedBomb::best); }),
    Info("Heat Check", [](TextWriter &out) { writeSeconds(out, heatCheck::best); }),
    Info("Drift Points", [](TextWriter &out) { originals::writePoints(out, driftPoints::best); }),
    Info("Repo Man, cars in a row", [](TextWriter &out) { out.append(repoMan::best); }),
    Action("Forget my records", resetRecords),
};

} // namespace

const Page originalsPage = {.title = "Vexx Originals", .items = items};
