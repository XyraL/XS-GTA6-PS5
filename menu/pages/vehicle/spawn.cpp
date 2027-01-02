#include "vehicle/vehicle.hpp"

#include "common/game_lists.hpp"
#include "common/spawned.hpp"
#include "vehicle/part_check.hpp"
#include "vehicle/personal.hpp"
#include "vehicle/tuning.hpp"

using namespace ol;

namespace {

bool spawnInside;
bool deletePrevious;
bool spawnInAir;
bool randomStyle;
bool customised;

Vehicle lastSpawned;
bool isCopy;                          /* the vehicle that is loading */
List<const VehiclePart> spawnedParts; /* for the vehicle that is loading */
Spawned<Vehicle, 8> shots;
Vec3 shotVelocity;

bool isAircraft(VehicleModel model) {
    const VehicleInfo *info = infoOf(model);
    return info && (info->kind == VehicleKind::Helicopter || info->kind == VehicleKind::Plane);
}

bool startsInAir(VehicleModel model) {
    return spawnInAir && spawnInside && isAircraft(model);
}

/* Some metres ahead of the player, and a bit above the ground, which a slope would otherwise hide a part of. */
VehicleRequest requestAhead(VehicleModel model, float distance) {
    constexpr Vec3 above = {.z = 1.0F};
    const Player player = Player::current();
    const Vec3 forward = player.forward();
    return {
        .model = model,
        .position = alongGround(player.position(), forward.horizontal() * distance) + above,
        .forward = forward,
    };
}

void startFlying(const Vehicle &vehicle) {
    constexpr float speed = 50.0F; /* metres per second */
    vehicle.startEngine();
    vehicle.setVelocity(vehicle.forward() * speed);
}

/* Tells the player when there is no new vehicle. */
void showResult(const Vehicle & /*vehicle*/, VehicleResult result) {
    if (result == VehicleResult::NotLoaded) {
        showHelp("The vehicle did not load. Try again.");
    } else if (result == VehicleResult::Refused) {
        showHelp("The game did not accept this vehicle.");
    }
}

/* The vehicles before the last one. The game cannot take one away while the player sits in it, and with Spawn inside
 * they do until the new one is there. So each of them waits here until it has been empty for a moment. */
class OldVehicles {
  public:
    void add(const Vehicle &vehicle) {
        if (vehicle && !personal::isIt(vehicle)) {
            vehicles_.add(vehicle);
            emptySince_ = tickNumber();
        }
    }

    void update() {
        constexpr uint32_t framesBetween = 5;
        constexpr uint32_t gettingOut = 30;
        if (vehicles_.isEmpty() || !isTick(framesBetween)) {
            return;
        }
        vehicles_.forgetGone();
        for (int32_t i = vehicles_.size() - 1; i >= 0; i--) {
            const Vehicle vehicle = vehicles_[i];
            const bool isUsedNow = isUsed(vehicle);
            if (isUsedNow) {
                emptySince_ = tickNumber();
            }
            const bool isPlayerOut = Player::current().vehicle() || tickNumber() - emptySince_ > gettingOut;
            if (!isUsedNow && isPlayerOut && vehicle.remove()) {
                vehicles_.forget(vehicle);
            }
        }
    }

    void forget() { vehicles_.forgetAll(); }

  private:
    /* By the player or by somebody who came along, such as a bodyguard. */
    static bool isUsed(const Vehicle &vehicle) {
        constexpr float radius = 200.0F; /* metres; aircraft start far away */
        static uintptr_t asked;
        static bool isAnybodyIn;
        asked = vehicle.object();
        isAnybodyIn = Player::current().vehicle().object() == asked;
        if (!isAnybodyIn) {
            eachNear(EntityKind::Person, radius, [](const Entity &entity) {
                const Person person = entity.asPerson();
                isAnybodyIn = isAnybodyIn || (person.vehicle().object() == asked && person.isAlive());
            });
        }
        return isAnybodyIn;
    }

    Spawned<Vehicle, 8> vehicles_;
    uint32_t emptySince_ = 0;
};

OldVehicles oldVehicles;

void spawned(const Vehicle &vehicle, VehicleResult result) {
    showResult(vehicle, result);
    if (!vehicle) {
        return;
    }
    if (deletePrevious && !isCopy) {
        oldVehicles.add(lastSpawned);
    }
    lastSpawned = vehicle;
    if (spawnInside) {
        Player::current().enter(vehicle);
    }
    if (spawnedParts.size() > 0) {
        part_check::wear(vehicle, spawnedParts);
    } else if (customised) {
        customise(vehicle);
    } else if (randomStyle) {
        paintRandomly(vehicle);
    }
    if (startsInAir(static_cast<VehicleModel>(vehicle.model()))) {
        startFlying(vehicle);
    }
}

void keepOldOnes() {
    if (!deletePrevious) {
        oldVehicles.forget();
    }
}

void deleteLast() {
    if (!lastSpawned.remove()) {
        showHelp("Nothing to delete, or you are in it.");
    }
}

constexpr Setting settings[] = {
    {"spawn_inside", spawnInside, true},     {"delete_previous", deletePrevious, true},
    {"spawn_in_air", spawnInAir, false},     {"spawn_random_style", randomStyle, false},
    {"spawn_customised", customised, false},
};

void openGroups(const Page & /*page*/) {
    static Catalog vehicles;
    vehicles = {
        .groups = vehicleGroups(),
        .choose = [](const CatalogEntry &entry) { spawnVehicle(vehicleOf(entry)); },
        .needs = needs<vehicleNeeds>,
    };
    vehicles.open(spawnPage);
}

constexpr Item optionItems[] = {
    Toggle("Spawn inside", spawnInside).about("You sit in every vehicle that you spawn"),
    Toggle("Aircraft spawn in the air", spawnInAir)
        .needs(needs<natives::entitySetVelocity, natives::vehicleKeepEngine, natives::vehicleStartEngine>)
        .about("They start 100 m up and already fly; needs Spawn inside"),
    Toggle("Delete previous spawn", deletePrevious)
        .onChange(keepOldOnes)
        .needs(needs<Entity::removeNeeds>)
        .about("The one before goes away once nobody sits in it; never your personal vehicle"),
    Toggle("Random style", randomStyle)
        .needs(needs<Vehicle::partNeeds>)
        .about("Every vehicle you spawn gets a random colour"),
    Toggle("Spawn customised", customised)
        .needs(needs<Vehicle::partNeeds>)
        .about("With random parts, a random colour and the best performance"),
    Action("Delete last spawned", deleteLast).needs(needs<Entity::removeNeeds>).about("Not while you sit in it"),
};

/* Returns false while another one loads. */
bool startSpawning(VehicleModel model, const VehicleVariant &look) {
    constexpr float distance = 6.0F; /* metres */
    constexpr Vec3 sky = {.z = 100.0F};
    VehicleRequest request = requestAhead(model, distance);
    request.look = look;
    if (startsInAir(model)) {
        request.inTheAir = true;
        request.position += sky;
    }
    return requestVehicle(request, spawned);
}

} // namespace

void spawnVehicle(VehicleModel model, const VehicleVariant &look, List<const VehiclePart> parts) {
    if (startSpawning(model, look)) {
        spawnedParts = parts;
        isCopy = false;
    }
}

void copyVehicle(VehicleModel model) {
    if (startSpawning(model, {})) {
        spawnedParts = {};
        isCopy = true;
    }
}

void spawnTrailer(VehicleModel model) {
    constexpr float distance = 10.0F; /* metres */
    requestVehicle(requestAhead(model, distance), showResult);
}

void shootVehicle(VehicleModel model, const Vec3 &from, const Vec3 &velocity) {
    const VehicleRequest request = {.model = model, .position = from, .forward = velocity, .inTheAir = true};
    const bool isAccepted = requestVehicle(request, [](const Vehicle &vehicle, VehicleResult /*result*/) {
        if (vehicle) {
            vehicle.setVelocity(shotVelocity);
            shots.add(vehicle);
        }
    });
    if (isAccepted) {
        shotVelocity = velocity;
    }
}

const Feature spawnFeature = {
    .settings = settings,
    .init =
        [] {
            lastSpawned = {};
            oldVehicles.forget();
        },
    .frame = [] { oldVehicles.update(); },
};

Page spawnPage = {.title = "Spawn Vehicle", .opened = openGroups, .keepsRows = true};

const Page spawnOptionsPage = {.title = "Spawn Options Menu", .items = optionItems};
