#include "xyral/powers.hpp"

#include "common/map_mark.hpp"
#include "common/screen_box.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace {

constexpr auto portalNeeds = listOf<mapMarkNeeds, screenBoxNeeds, Entity::moveNeeds, Player::teleportNeeds,
                                    menu::natives::entitySetHeading, Entity::velocityNeeds>;

constexpr Item items[] = {
    Section("Rewind"),
    Toggle("Rewind", rewinding::isOn)
        .icon(icons::arrowDown)
        .needs(needs<rewindNeeds>)
        .about("Hold the button to go back up to 10 seconds, with your car, your speed and your health"),
    Choice("Hold", rewinding::button, rewinding::buttonNames).withoutPosition(),
    Number("Speed", rewinding::speed, rewinding::speedRange, "x").about("How much faster than it happened"),
    Section("Stop time"),
    Toggle("Stop time", stopTime::isOn)
        .icon(icons::clock)
        .needs(needs<stopTimeNeeds>)
        .about("People and cars around you stand still and you do not; off, and they go on as before"),
    Number("Within", stopTime::radius, stopTime::radiusRange, " m"),
    Section("Portals"),
    Action("Put a portal where I look", portals::putWhereLooked)
        .icon(icons::disc)
        .needs(needs<portalNeeds, cameraRayNeeds>)
        .about("Do it twice, then walk or drive into one and come out of the other"),
    Action("Put a portal in front of me", portals::putHere).needs(needs<portalNeeds>),
    Toggle("Portal gun", portals::isGunOn)
        .icon(icons::gun)
        .needs(needs<portalNeeds, shotNeeds>)
        .about("Each shot puts one where it lands; the two take turns"),
    Toggle("Traffic uses them too", portals::carsToo).needs(needs<portalNeeds, nearbyNeeds>),
    Choice("Colours", portals::colors, portals::colorNames).withoutPosition(),
    Action("Remove both portals", portals::removeBoth).icon(icons::cross),
};

} // namespace

const Page powersPage = {.title = "Powers", .items = items};
