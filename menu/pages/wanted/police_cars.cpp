#include "wanted/wanted.hpp"

#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

/* A look of a police vehicle: the variant in the upper half of the number, and the detail in the lower one. */
constexpr CatalogEntry look(const char *name, const char *variant, const char *detail = nullptr) {
    const uint64_t high = static_cast<uint64_t>(textKeyOf(variant)) << 32U;
    return {.name = name, .id = high | (detail == nullptr ? 0U : textKeyOf(detail))};
}

/* One that is a model by itself. */
constexpr CatalogEntry whole(const char *name, const char *variant) {
    const uint64_t high = static_cast<uint64_t>(textKeyOf(variant)) << 32U;
    return {.name = name, .id = high | VehicleVariant::whole};
}

constexpr CatalogEntry buffalo6[] = {
    look("Standard", "buffalo6_police_main"),
    look("Belville", "buffalo6_police_main", "buffalo6_police_belville"),
    look("Capri Police", "buffalo6_police_main", "buffalo6_police_capripolice"),
    look("Highway Patrol", "buffalo6_police_main", "buffalo6_police_highwaypatrol"),
    look("NOOSE", "buffalo6_police_main", "buffalo6_police_noose"),
    whole("Police", "buffalo6_police_preset1"),
    whole("Vice-Dale Police", "buffalo6_police_vicedale_preset0"),
    look("Unmarked", "buffalo6_police_main", "buffalo6_police_unmarked"),
    look("Vice Beach", "buffalo6_police_main", "buffalo6_police_vicebeach"),
    look("Vice City", "buffalo6_police_main", "buffalo6_police_vicecity"),
    look("Vice-Dale", "buffalo6_police_main", "buffalo6_police_vicedale"),
    look("Waning Sands", "buffalo6_police_main", "buffalo6_police_waning_sands"),
};

constexpr CatalogEntry buffalo[] = {
    look("Standard", "buffalo_police_main"),
};

constexpr CatalogEntry stanierg2[] = {
    look("Standard", "stanierg2_police_main"),
    look("Hamlet", "stanierg2_police_main", "stanierg2_police_hamlet"),
    look("Leonard County", "stanierg2_police_main", "stanierg2_police_leonardcounty"),
    look("Lummox County", "stanierg2_police_main", "stanierg2_police_lummoxcounty"),
    look("NOOSE", "stanierg2_police_main", "stanierg2_police_noose"),
    look("Port Gellhorn", "stanierg2_police_main", "stanierg2_police_portgellhorn"),
    whole("Police Pat Down", "stanierg2_police_ie_cop_patdown_preset1"),
    whole("Leonard County Police", "stanierg2_police_leonardcounty_preset1"),
    whole("Police", "stanierg2_police_spec_preset0"),
    look("Unmarked", "stanierg2_police_main", "stanierg2_police_unmarked"),
    look("VCPD", "stanierg2_police_main", "stanierg2_police_vcpd"),
};

constexpr CatalogEntry montagne[] = {
    look("Standard", "montagne_police_main"),
    look("Highway Patrol", "montagne_police_main", "montagne_police_highwaypatrol"),
    look("Kelly County", "montagne_police_main", "montagne_police_kellycounty"),
    look("Key Lento", "montagne_police_main", "montagne_police_keylento"),
    look("Leonard County", "montagne_police_main", "montagne_police_leonardcounty"),
    look("NOOSE", "montagne_police_main", "montagne_police_noose"),
    whole("Leonard County Police", "montagne_police_leonardcounty_preset0"),
    whole("Police", "montagne_police_spec_preset0"),
    look("Unmarked", "montagne_police_main", "montagne_police_unmarked"),
    look("VCPD", "montagne_police_main", "montagne_police_vcpd"),
    look("Vice-Dale", "montagne_police_main", "montagne_police_vicedale"),
    look("National Coast Guard", "montagne_police_main", "montagne_police_nationalcoastguard"),
};

constexpr CatalogEntry lowline[] = {
    look("Standard", "lowline_police_main"),
    look("Ambrosia", "lowline_police_main", "lowline_police_ambrosia"),
    look("Key Lento", "lowline_police_main", "lowline_police_keylento"),
    look("Leonard County", "lowline_police_main", "lowline_police_leonardcounty"),
    look("Mariana County", "lowline_police_main", "lowline_police_marianacounty"),
    look("NOOSE", "lowline_police_main", "lowline_police_noose"),
    whole("Police", "lowline_police_preset1"),
    whole("Vice City Police", "lowline_police_vicecity_preset0"),
    whole("Vice-Dale Police", "lowline_police_vicedale_preset0"),
    look("Unmarked", "lowline_police_main", "lowline_police_unmarked"),
    look("VCPD", "lowline_police_main", "lowline_police_vcpd"),
};

constexpr CatalogEntry gauntlet4[] = {
    look("Standard", "gauntlet4_police_main"),
    whole("Police", "gauntlet4_police_preset1"),
    whole("Highway Patrol", "gauntlet4_police_highwaypatrol_preset0"),
    look("Unmarked", "gauntlet4_police_main", "gauntlet4_police_unmarked"),
};

constexpr CatalogEntry coquette4[] = {
    look("Standard", "coquette4_police_main"),
    whole("Police Capri", "coquette4_excon_police_capri_preset1"),
    whole("Police Base", "coquette4_police_base_preset0"),
};

constexpr CatalogEntry tempesta[] = {
    look("Standard", "tempesta_police_main"),
    whole("Police Oceanbeach", "tempesta_excon_police_oceanbeach_preset1"),
    whole("Police Base", "tempesta_police_base_preset0"),
};

constexpr CatalogEntry granger[] = {
    look("Standard", "granger_police_main"),
    look("Hamlet", "granger_police_main", "granger_police_hamlet"),
    look("Lummox County", "granger_police_main", "granger_police_lummoxcounty"),
    look("Lummox County K9", "granger_police_main", "granger_police_lummoxcountyk9"),
    look("Mariana County", "granger_police_main", "granger_police_marianacounty"),
    look("Unmarked", "granger_police_main", "granger_police_unmarked"),
    look("Vice-Dale", "granger_police_main", "granger_police_vicedale"),
};

constexpr CatalogEntry landstalker2[] = {
    look("Standard", "landstalker2_police_main"),
    look("Belville", "landstalker2_police_main", "landstalker2_police_belville"),
    look("Capri", "landstalker2_police_main", "landstalker2_police_capri"),
    look("Unmarked", "landstalker2_police_main", "landstalker2_police_unmarked"),
    look("Vice-Dale", "landstalker2_police_main", "landstalker2_police_vicedale"),
};

constexpr CatalogEntry aleutian[] = {
    look("Standard", "aleutian_police_main"),
};

constexpr CatalogEntry bison1800[] = {
    look("Standard", "bison1800_police_main"),
    look("Ambrosia", "bison1800_police_main", "bison1800_police_ambrosia"),
    look("Kelly County", "bison1800_police_main", "bison1800_police_kellycounty"),
    look("Leonard County", "bison1800_police_main", "bison1800_police_leonardcounty"),
    look("Lummox County", "bison1800_police_main", "bison1800_police_lummoxcounty"),
    look("Mariana County", "bison1800_police_main", "bison1800_police_marianacounty"),
    look("NOOSE", "bison1800_police_main", "bison1800_police_noose"),
    look("Port Gellhorn", "bison1800_police_main", "bison1800_police_portgellhorn"),
    look("Unmarked", "bison1800_police_main", "bison1800_police_unmarked"),
    look("Vice Beach", "bison1800_police_main", "bison1800_police_vicebeach"),
    look("Vice-Dale", "bison1800_police_main", "bison1800_police_vicedale"),
    look("National Coast Guard", "bison1800_police_main", "bison1800_police_nationalcoastguard"),
};

constexpr CatalogEntry bison900[] = {
    look("Standard", "bison900_police_main"),
    look("Unmarked", "bison900_police_main", "bison900_police_unmarked"),
    look("Watson Bay", "bison900_police_main", "bison900_police_watsonbay"),
};

constexpr CatalogEntry burrito[] = {
    look("Standard", "burrito_police_main"),
    look("Ambrosia", "burrito_police_main", "burrito_police_ambrosia"),
    look("Belville", "burrito_police_main", "burrito_police_belville"),
    look("Unmarked", "burrito_police_main", "burrito_police_unmarked"),
};

constexpr CatalogEntry sovereign107[] = {
    look("Standard", "sovereign107_police_main"),
    look("Capri Police", "sovereign107_police_main", "sovereign107_police_capripolice"),
    look("Highway Patrol", "sovereign107_police_main", "sovereign107_police_highwaypatrol"),
    look("Leonard County", "sovereign107_police_main", "sovereign107_police_leonardcounty"),
    look("Lummox County", "sovereign107_police_main", "sovereign107_police_lummoxcounty"),
    look("VCPD", "sovereign107_police_main", "sovereign107_police_vcpd"),
    look("Vice Beach", "sovereign107_police_main", "sovereign107_police_vicebeach"),
    look("Vice-Dale", "sovereign107_police_main", "sovereign107_police_vicedale"),
};

constexpr CatalogEntry scorcher[] = {
    look("Standard", "scorcher_police_main"),
    look("Capri", "scorcher_police_main", "scorcher_police_capri"),
    whole("Police", "scorcher_police_preset0"),
    look("Vice Beach", "scorcher_police_main", "scorcher_police_vicebeach"),
};

constexpr CatalogEntry blast[] = {
    look("Standard", "blast_police_main"),
    look("Capri", "blast_police_main", "blast_police_capri"),
    look("Leonard County", "blast_police_main", "blast_police_leonardcounty"),
    look("Port Gellhorn", "blast_police_main", "blast_police_portgellhorn"),
    whole("Police", "blast_police_preset0"),
    look("Vice Beach", "blast_police_main", "blast_police_vicebeach"),
    look("Watson Bay", "blast_police_main", "blast_police_watsonbay"),
};

constexpr CatalogEntry verus[] = {
    look("Standard", "verus_police_main"),
    look("Kelly County", "verus_police_main", "verus_police_kellycounty"),
    look("Leonard County", "verus_police_main", "verus_police_leonardcounty"),
    whole("Police", "verus_police_preset0"),
    look("Vice Beach", "verus_police_main", "verus_police_vicebeach"),
};

constexpr CatalogEntry riot[] = {
    look("Standard", "riot_police_main"),
    look("Capri", "riot_police_main", "riot_police_capri"),
    look("Leonard County", "riot_police_main", "riot_police_leonardcounty"),
    look("Vice-Dale", "riot_police_main", "riot_police_vicedale"),
};

constexpr CatalogEntry apc[] = {
    look("Standard", "apc_police_main"),
    look("NOOSE", "apc_police_main", "apc_police_noose"),
};

constexpr CatalogEntry patriot3[] = {
    look("Standard", "patriot3_police_main"),
    look("NOOSE", "patriot3_police_main", "patriot3_police_noose"),
    look("Turret", "patriot3_police_main", "patriot3_police_turret"),
};

constexpr CatalogEntry rhino[] = {
    look("Standard", "rhino_police_main"),
    look("NOOSE", "rhino_police_main", "rhino_police_noose"),
};

constexpr CatalogEntry stockade[] = {
    look("Standard", "stockade_police_main"),
    look("Kelly County", "stockade_police_main", "stockade_police_kellycounty"),
    look("Lummox County", "stockade_police_main", "stockade_police_lummoxcounty"),
    look("Mariana County", "stockade_police_main", "stockade_police_marianacounty"),
    look("Vice-Dale", "stockade_police_main", "stockade_police_vicedale"),
};

constexpr CatalogEntry dinghy[] = {
    look("Standard", "dinghy_police_main"),
    look("Ambrosia", "dinghy_police_main", "dinghy_police_ambrosia"),
    look("Kelly County", "dinghy_police_main", "dinghy_police_kellycounty"),
    look("Lummox County", "dinghy_police_main", "dinghy_police_lummoxcounty"),
    look("Mariana County", "dinghy_police_main", "dinghy_police_marianacounty"),
    look("NOOSE", "dinghy_police_main", "dinghy_police_noose"),
    whole("Police", "dinghy_police_spec_preset0"),
    look("Watson Bay", "dinghy_police_main", "dinghy_police_watsonbay"),
};

constexpr CatalogEntry coastguard[] = {
    look("Standard", "coastguard_police_main"),
    look("Kelly County", "coastguard_police_main", "coastguard_police_kellycounty"),
    look("Leonard County", "coastguard_police_main", "coastguard_police_leonardcounty"),
    look("Lummox County", "coastguard_police_main", "coastguard_police_lummoxcounty"),
    look("Mariana County", "coastguard_police_main", "coastguard_police_marianacounty"),
    look("NOOSE", "coastguard_police_main", "coastguard_police_noose"),
    whole("Police", "coastguard_police_spec_preset0"),
    look("Vice-Dale", "coastguard_police_main", "coastguard_police_vicedale"),
};

constexpr CatalogEntry skivvy[] = {
    look("Standard", "skivvy_police_main"),
    look("Belville", "skivvy_police_main", "skivvy_police_belville"),
    look("Leonard County", "skivvy_police_main", "skivvy_police_leonardcounty"),
    look("VCPD", "skivvy_police_main", "skivvy_police_vcpd"),
    look("Vice Beach", "skivvy_police_main", "skivvy_police_vicebeach"),
    look("Vice-Dale", "skivvy_police_main", "skivvy_police_vicedale"),
};

constexpr CatalogEntry lurepredator[] = {
    look("Standard", "lurepredator_police_main"),
    look("Ambrosia", "lurepredator_police_main", "lurepredator_police_ambrosia"),
    look("Lummox County", "lurepredator_police_main", "lurepredator_police_lummoxcounty"),
    look("Mariana County", "lurepredator_police_main", "lurepredator_police_marianacounty"),
    look("Port Gellhorn", "lurepredator_police_main", "lurepredator_police_portgellhorn"),
    whole("Police", "lurepredator_police_spec_preset0"),
    look("VCPD", "lurepredator_police_main", "lurepredator_police_vcpd"),
    look("Vice-Dale", "lurepredator_police_main", "lurepredator_police_vicedale"),
    look("Watson Bay", "lurepredator_police_main", "lurepredator_police_watsonbay"),
};

constexpr CatalogEntry rhode[] = {
    look("Standard", "rhode_police_main"),
    look("Kelly County", "rhode_police_main", "rhode_police_kellycounty"),
    look("Key Lento", "rhode_police_main", "rhode_police_keylento"),
    look("Leonard County", "rhode_police_main", "rhode_police_leonardcounty"),
    whole("Police", "rhode_police_spec_preset0"),
    look("Vice Beach", "rhode_police_main", "rhode_police_vicebeach"),
    look("National Coast Guard", "rhode_police_main", "rhode_police_nationalcoastguard"),
};

constexpr CatalogEntry airgator[] = {
    look("Standard", "airgator_police_main"),
    look("Kelly County", "airgator_police_main", "airgator_police_kellycounty"),
    look("Mariana County", "airgator_police_main", "airgator_police_marianacounty"),
};

constexpr CatalogEntry polmav[] = {
    look("Standard", "polmav_police_main"),
    look("Kelly County", "polmav_police_main", "polmav_police_kellycounty"),
    look("Leonard County", "polmav_police_main", "polmav_police_leonardcounty"),
    look("Lummox County", "polmav_police_main", "polmav_police_lummoxcounty"),
    look("Mariana County", "polmav_police_main", "polmav_police_marianacounty"),
    look("NOOSE", "polmav_police_main", "polmav_police_noose"),
    whole("Police", "polmav_police_spec_preset0"),
    look("Vice-Dale", "polmav_police_main", "polmav_police_vicedale"),
};

constexpr CatalogEntry buzzard[] = {
    look("Standard", "buzzard_police_main"),
    look("Kelly County", "buzzard_police_main", "buzzard_police_kellycounty"),
    look("Leonard County", "buzzard_police_main", "buzzard_police_leonardcounty"),
    look("Lummox County", "buzzard_police_main", "buzzard_police_lummoxcounty"),
    look("Mariana County", "buzzard_police_main", "buzzard_police_marianacounty"),
    look("NOOSE", "buzzard_police_main", "buzzard_police_noose"),
    whole("Police", "buzzard_police_preset0"),
    look("VCPD", "buzzard_police_main", "buzzard_police_vcpd"),
    look("Vice-Dale", "buzzard_police_main", "buzzard_police_vicedale"),
};

constexpr CatalogEntry valkyrie[] = {
    look("Standard", "valkyrie_police_main"),
    look("Kelly County", "valkyrie_police_main", "valkyrie_police_kellycounty"),
    look("Leonard County", "valkyrie_police_main", "valkyrie_police_leonardcounty"),
    look("Lummox County", "valkyrie_police_main", "valkyrie_police_lummoxcounty"),
    look("NOOSE", "valkyrie_police_main", "valkyrie_police_noose"),
    look("Vice-Dale", "valkyrie_police_main", "valkyrie_police_vicedale"),
};

constexpr CatalogGroup groups[] = {
    {.name = "'19 Buffalo", .icon = icons::car, .entries = buffalo6},
    {.name = "'07 Buffalo", .icon = icons::car, .entries = buffalo},
    {.name = "Stanier", .icon = icons::car, .entries = stanierg2},
    {.name = "Montagne", .icon = icons::car, .entries = montagne},
    {.name = "Lowline", .icon = icons::car, .entries = lowline},
    {.name = "Gauntlet Hellfire", .icon = icons::car, .entries = gauntlet4},
    {.name = "Coquette D10", .icon = icons::car, .entries = coquette4},
    {.name = "Tempesta", .icon = icons::car, .entries = tempesta},
    {.name = "Granger", .icon = icons::van, .entries = granger},
    {.name = "Landstalker XL", .icon = icons::van, .entries = landstalker2},
    {.name = "Aleutian", .icon = icons::van, .entries = aleutian},
    {.name = "Bison 1800", .icon = icons::van, .entries = bison1800},
    {.name = "Bison 900", .icon = icons::van, .entries = bison900},
    {.name = "'98 Burrito", .icon = icons::van, .entries = burrito},
    {.name = "Sovereign (bike)", .icon = icons::motorcycle, .entries = sovereign107},
    {.name = "Scorcher (bicycle)", .icon = icons::motorcycle, .entries = scorcher},
    {.name = "Blast (scooter)", .icon = icons::motorcycle, .entries = blast},
    {.name = "Verus (quad)", .icon = icons::motorcycle, .entries = verus},
    {.name = "Riot van", .icon = icons::truck, .entries = riot},
    {.name = "APC", .icon = icons::truck, .entries = apc},
    {.name = "'92 Patriot", .icon = icons::truck, .entries = patriot3},
    {.name = "Rhino tank", .icon = icons::truck, .entries = rhino},
    {.name = "Stockade", .icon = icons::truck, .entries = stockade},
    {.name = "Dinghy", .icon = icons::boat, .entries = dinghy},
    {.name = "Coastguard boat", .icon = icons::boat, .entries = coastguard},
    {.name = "Skivvy", .icon = icons::boat, .entries = skivvy},
    {.name = "Lure Predator", .icon = icons::boat, .entries = lurepredator},
    {.name = "Rhode", .icon = icons::boat, .entries = rhode},
    {.name = "Airboat", .icon = icons::boat, .entries = airgator},
    {.name = "Police Maverick", .icon = icons::helicopter, .entries = polmav},
    {.name = "Buzzard", .icon = icons::helicopter, .entries = buzzard},
    {.name = "Valkyrie", .icon = icons::helicopter, .entries = valkyrie},
};

/* In the order of the groups. */
constexpr VehicleModel models[] = {
    static_cast<VehicleModel>(hashOf("buffalo6")),
    static_cast<VehicleModel>(hashOf("buffalo")),
    static_cast<VehicleModel>(hashOf("stanierg2")),
    static_cast<VehicleModel>(hashOf("montagne")),
    static_cast<VehicleModel>(hashOf("lowline")),
    static_cast<VehicleModel>(hashOf("gauntlet4")),
    static_cast<VehicleModel>(hashOf("coquette4")),
    static_cast<VehicleModel>(hashOf("tempesta")),
    static_cast<VehicleModel>(hashOf("granger")),
    static_cast<VehicleModel>(hashOf("landstalker2")),
    static_cast<VehicleModel>(hashOf("aleutian")),
    static_cast<VehicleModel>(hashOf("bison1800")),
    static_cast<VehicleModel>(hashOf("bison900")),
    static_cast<VehicleModel>(hashOf("burrito")),
    static_cast<VehicleModel>(hashOf("sovereign107")),
    static_cast<VehicleModel>(hashOf("scorcher")),
    static_cast<VehicleModel>(hashOf("blast")),
    static_cast<VehicleModel>(hashOf("verus")),
    static_cast<VehicleModel>(hashOf("riot")),
    static_cast<VehicleModel>(hashOf("apc")),
    static_cast<VehicleModel>(hashOf("patriot3")),
    static_cast<VehicleModel>(hashOf("rhino")),
    static_cast<VehicleModel>(hashOf("stockade")),
    static_cast<VehicleModel>(hashOf("dinghy")),
    static_cast<VehicleModel>(hashOf("coastguard")),
    static_cast<VehicleModel>(hashOf("skivvy")),
    static_cast<VehicleModel>(hashOf("lurepredator")),
    static_cast<VehicleModel>(hashOf("rhode")),
    static_cast<VehicleModel>(hashOf("airgator")),
    static_cast<VehicleModel>(hashOf("polmav")),
    static_cast<VehicleModel>(hashOf("buzzard")),
    static_cast<VehicleModel>(hashOf("valkyrie")),
};
static_assert(count(models) == count(groups), "one model for each group");

void choose(const CatalogEntry &entry) {
    for (int32_t i = 0; i < count(groups); i++) {
        if (&entry >= groups[i].entries.begin() && &entry < groups[i].entries.end()) {
            spawnVehicle(models[i], {.variant = static_cast<uint32_t>(entry.id >> 32U),
                                     .detail = static_cast<uint32_t>(entry.id)});
        }
    }
}

void openCars(const Page & /*page*/) {
    static Catalog cars;
    cars = {.groups = groups, .choose = choose, .needs = needs<vehicleNeeds>};
    cars.open(policeCarsPage);
}

} // namespace

Page policeCarsPage = {.title = "Police vehicles", .opened = openCars, .keepsRows = true};
