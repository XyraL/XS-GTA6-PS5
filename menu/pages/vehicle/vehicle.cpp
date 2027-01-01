#include "vehicle/vehicle.hpp"

#include "misc/misc.hpp"
#include "vehicle/custom_cars.hpp"
#include "vehicle/customize.hpp"
#include "vehicle/engine_sound.hpp"
#include "vehicle/garage.hpp"
#include "vehicle/handling.hpp"
#include "vehicle/personal.hpp"
#include "vehicle/plate.hpp"
#include "vehicle/size.hpp"
#include "vehicle/stance.hpp"
#include "vehicle/tuning.hpp"

using namespace ol;

namespace {

int32_t dirt; /* percent */

/* The player's vehicle, or the last one. Says so when there is none. */
Vehicle vehicleToFix() {
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle) {
        showHelp("Get in a vehicle first.");
    }
    return vehicle;
}

void repair() {
    if (const Vehicle vehicle = vehicleToFix()) {
        repairVehicle(vehicle);
    }
}

void wash() {
    dirt = 0;
    vehicleToFix().wash();
}

void setDirt() {
    menu::natives::vehicleSetDirt.call(Player::current().lastVehicle(), static_cast<float>(dirt) / 100.0F);
}

constexpr IntRange dirtRange = {.min = 0, .max = 100, .step = 10, .initial = 0};

constexpr Item plateItems[] = {
    Choice("Plate text", plate::choice, plate::texts)
        .onConfirm(plate::useChoice)
        .needs(needs<plateNeeds>)
        .about("Cross puts it on the plates of your vehicle"),
    Action("Write my own plate", plate::typeOwn)
        .needs(needs<plateNeeds, typingNeeds>)
        .about("Up to 8 letters and digits, for the vehicle you used last"),
    Action("Random plate", plate::useRandom).needs(needs<menu::natives::vehicleRandomPlate>),
};

constexpr Item personalItems[] = {
    Action("Make this my personal vehicle", personal::choose)
        .needs(needs<personalNeeds>)
        .about("Marks your vehicle on the map, so that you can bring it to you"),
    Action("Bring my personal vehicle", personal::bring)
        .needs(needs<personalNeeds, natives::entityMove, natives::vehicleOnGround>)
        .about("Puts it 5 m in front of you; when it is gone, also after a restart, you get the same one anew"),
    Action("Forget my personal vehicle", personal::forget)
        .needs(needs<personalNeeds>)
        .about("Removes the mark; the vehicle stays where it is"),
};

constexpr Page platesPage = {.title = "Plates", .items = plateItems};
constexpr Page personalPage = {.title = "Personal vehicle", .items = personalItems};

constexpr Item items[] = {
    Section("Get a vehicle"),
    Submenu("Spawn Vehicle", spawnPage).icon(icons::carSport),
    Submenu("Game Ready Vehicles", looksPage)
        .icon(icons::carSport)
        .about("Vehicles with the colours and parts that the game gives them"),
    Submenu("Custom Cars", customCarsPage).icon(icons::carSport).about("Your own cars, from files in a folder"),
    Submenu("Spawn Options Menu", spawnOptionsPage).icon(icons::toolbox),
    Submenu("Garage Menu", garagePage).icon(icons::carSide),
    Submenu("Personal vehicle", personalPage)
        .icon(icons::carKey)
        .about("One that stays yours: bring it to you from anywhere"),
    Section("Looks"),
    Submenu("Customize", customizePage).icon(icons::wrench),
    Submenu("Paint", paintPage).icon(icons::toolbox),
    Submenu("Stance & Wheels", stancePage),
    Submenu("Vehicle size", sizePage).about("Giant and tiny vehicles"),
    Submenu("Plates", platesPage).about("Your own text on the plates"),
    Section("Driving"),
    Submenu("Driving", drivingPage),
    Submenu("Handling", handlingPage),
    Submenu("Vehicle Controls", controlsPage),
    Submenu("Stunts & tricks", stuntsPage)
        .icon(icons::raceFlag)
        .about("Drift, hydraulics, two wheels, instant stop and auto-drive"),
    Submenu("Car weapons & damage", carDamagePage)
        .icon(icons::bomb)
        .about("Guns and bombs on your car, and ways to wreck it"),
    Submenu("Engine sound", engineSoundPage).about("Your vehicle sounds like another one"),
    Toggle("Max performance", maxPerformance)
        .needs(needs<Vehicle::partNeeds>)
        .about("The best brakes, gearbox and turbo while you drive; then it gets its own back"),
    Section("Repair & protect"),
    Submenu("Protection", protectionPage).icon(icons::truck),
    Action("Repair vehicle", repair).needs(needs<Vehicle::repairNeeds>),
    Action("Fix engine", [] { vehicleToFix().repairEngine(); })
        .needs(needs<Vehicle::engineNeeds>)
        .about("Only the engine: dents stay"),
    Action("Refill fuel & charger", [] { vehicleToFix().setFuel(1.0F); }).needs(needs<natives::vehicleSetFuel>),
    Action("Flip upright", [] { putUpright(vehicleToFix()); })
        .needs(needs<uprightNeeds>)
        .about("Puts your vehicle back on its wheels"),
    Action("Wash", wash).needs(needs<natives::vehicleWash>),
    Number("Dirt (%)", dirt, dirtRange).onChange(setDirt).needs(needs<menu::natives::vehicleSetDirt>),
    Section("More"),
    Submenu("Radio Menu", radioPage).icon(icons::disc).about("Stations, songs and your own music"),
    Submenu("Towing", towingPage),
    Submenu("Extras", extrasPage),
};

} // namespace

const Page vehiclePage = {.title = "Vehicles Menu", .items = items};
