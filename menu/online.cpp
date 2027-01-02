#include "online/online.hpp"
#include "common/slow_motion.hpp"
#include "common/update_row.hpp"
#include "online/admin.hpp"
#include "online/join.hpp"
#include "online/server_settings.hpp"
#include "online/servers.hpp"
#include "online/voice.hpp"
#include "self/self.hpp"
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
    Section("Typing"),
    Toggle("Keyboard of the PS5", config.systemKeyboard)
        .needs(needs<systemKeyboardNeeds>)
        .about("Has every letter, but the game stops while it is open. Off is our own, and you play on"),
    Section("Updates"),
    Info("Version", writeUpdate),
    Toggle("Update by itself", config.autoUpdate)
        .about("Loads newer versions from xyralscripts.dev. You keep sending the same file"),
};

/* What a host can set for everybody needs these too. Nobody sees their own options here. */
constexpr Feature slowMotionFeature = {.frame = slowMotion::update};

const Feature *const features[] = {&onlineFeature,  &serverSettingsFeature, &adminFeature,
                                   &voiceFeature,   &joinFeature,           &serversFeature,
                                   &densityFeature, &movementFeature,       &slowMotionFeature};

} // namespace

const Page linkSettingsPage = {.title = "Settings", .items = settingsItems};

const MenuDefinition ol::menuDefinition = {.firstPage = onlinePage, .features = features};
