#pragma once

#include "core/settings_places.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

/* Where the code to search is, and two variables of the game that tell the functions that use them from others that
 * look the same. */
struct SettingsSearch {
    uint64_t start;
    uint64_t end;
    uint64_t textFiles;     /* addresses::textFiles */
    uint64_t pageAttribute; /* in addresses::settingAttributes */
};

/* Looks through the game's code for the places where it makes the pages of its settings. When one is missing, all of
 * them are 0 and the log tells what was found. Takes a moment, and only reads. */
SettingsPlaces findSettingsPlaces(const Process &process, const SettingsSearch &search);

} // namespace ol::loader
