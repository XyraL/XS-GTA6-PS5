#pragma once

#include "common/fight.hpp"
#include "ol/ol.hpp"

/* Purge night: from 22:00 until the morning nothing is a crime, and everybody turns on everybody. */
namespace purge {

/* While it is on, the police leave the player alone and there are no stars. */
extern bool isOn;

extern bool huntsPlayer; /* half of the people come for the player */
extern bool armsPeople;
extern bool cutsPower;

} // namespace purge

extern const ol::Feature purgeFeature;

inline constexpr auto purgeNeeds =
    ol::listOf<ol::nearbyNeeds, fightNeeds, ol::World::timeNeeds, ol::Player::wantedNeeds, menu::natives::policeIgnore,
               menu::natives::crimesIgnore>;
