#pragma once

#include "ol/ol.hpp"

extern const ol::Page wantedPage;
extern const ol::Feature wantedFeature;

/* Police vehicles: every look of them that the game has */
extern ol::Page policeCarsPage;

/* Nobody minds the player, and nothing is a crime. */
extern bool incognito;
inline constexpr auto incognitoNeeds = ol::listOf<ol::Player::wantedNeeds, menu::natives::peopleIgnore,
                                                  menu::natives::policeIgnore, menu::natives::crimesIgnore>;
