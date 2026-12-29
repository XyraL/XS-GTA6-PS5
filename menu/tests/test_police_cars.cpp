#include "check.hpp"
#include "fake_street.hpp"

#include "ol/ol.hpp"

/* The police vehicles in the Police Menu. */

using namespace ol;

TEST(thereIsAPageOfPoliceVehicles) {
    using Street = FakeStreet;
    test::start();
    Street::use();
    test::putRest(needs<vehicleNeeds>);
    test::openMenu();
    CHECK(test::choose("Police Menu"));
    CHECK(test::choose("Police vehicles"));
    Street::lookModel = static_cast<uint64_t>(VehicleModel::Buffalo19);
    CHECK(test::choose("'19 Buffalo (12)"));
    CHECK(test::choose("Vice City"));
    test::frames(30);
    CHECK_EQUAL(Street::carModels.size(), 1U);
    CHECK_EQUAL(Street::carModels[0], textKeyOf("buffalo6_police_main"));
}
