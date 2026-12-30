#pragma once

#include "ol/settings_tab.hpp"

namespace ol {

void resetSettingsTab();

/* Once per frame, after the features. Takes over what the player changed on the tab, and shows there what changed in
 * the menu. */
void updateSettingsTab();

} // namespace ol
