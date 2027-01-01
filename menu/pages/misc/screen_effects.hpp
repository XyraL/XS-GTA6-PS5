#pragma once

#include "ol/ol.hpp"

/* The game's own effects. The names are the ones it uses, and not every one does something everywhere. */
extern const ol::List<const ol::CatalogGroup> screenEffectGroups;

/* nullptr when there is none. */
const ol::CatalogEntry *findScreenEffect(uint32_t id);
const ol::CatalogEntry *findScreenEffect(const char *name);
