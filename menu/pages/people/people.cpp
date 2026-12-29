#include "people/people.hpp"

#include "bodyguard/bodyguard.hpp"
#include "misc/misc.hpp"
#include "spooner/spooner.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Section("People"),
    Submenu("Bodyguard Menu", bodyguardPage)
        .icon(icons::people)
        .about("Up to 16 guards who follow you and fight for you"),
    Submenu("Companions", companionsPage).icon(icons::heart),
    Submenu("Convoy", convoyPage).icon(icons::truck),
    Submenu("Chauffeur", chauffeurPage).icon(icons::carSide),
    Submenu("Other peds", otherPedsPage).icon(icons::person),
    Section("Objects"),
    Submenu("Object Spooner Menu", spoonerPage)
        .icon(icons::backpack)
        .about("Put objects, people and animals wherever you want"),
    Submenu("Inspector Menu", inspectorPage)
        .icon(icons::eye)
        .about("Tells you what something is, and lets you change what is around you"),
};

} // namespace

const Page peoplePage = {.title = "People & Objects Menu", .items = items};
