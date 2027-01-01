#include "online/online.hpp"
#include "online/join.hpp"
#include "online/servers.hpp"
#include "world/density.hpp"

#include "ol/ol.hpp"

/* LINK.elf: only the multiplayer, alone or beside another menu. `make online` builds it. */

using namespace ol;

namespace {

constexpr Item settingsItems[] = {
    Section("Open this menu"),
    Choice("Left button", config.openLeft, openLeftNames),
    Choice("Right button", config.openRight, openRightNames),
    Section("Look"),
    Choice("Theme", config.theme.accent, accentNames),
    Number("Size", config.theme.scale, layout::scale, "%"),
    Choice("Place", config.theme.anchor, anchorNames),
};

const Feature *const features[] = {&onlineFeature, &joinFeature, &serversFeature, &densityFeature};

} // namespace

const Page linkSettingsPage = {.title = "Settings", .items = settingsItems};

const MenuDefinition ol::menuDefinition = {.firstPage = onlinePage, .features = features};
