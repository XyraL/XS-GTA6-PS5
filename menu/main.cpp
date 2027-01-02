#include "about/about.hpp"
#include "animations/animations.hpp"
#include "animations/behaviour.hpp"
#include "animations/paired.hpp"
#include "bodyguard/bodyguard.hpp"
#include "files/files.hpp"
#include "misc/bodycam.hpp"
#include "misc/colours.hpp"
#include "misc/crash_camera.hpp"
#include "misc/drone.hpp"
#include "misc/film_looks.hpp"
#include "misc/graphics.hpp"
#include "misc/minimap_shape.hpp"
#include "misc/misc.hpp"
#include "misc/nearby_pages.hpp"
#include "misc/night_goggles.hpp"
#include "misc/photo.hpp"
#include "misc/wireframe.hpp"
#include "online/admin.hpp"
#include "online/join.hpp"
#include "online/online.hpp"
#include "online/server_settings.hpp"
#include "online/servers.hpp"
#include "online/voice.hpp"
#include "originals/originals.hpp"
#include "particles/particles.hpp"
#include "pcmods/pcmods.hpp"
#include "people/people.hpp"
#include "scripts/scripts.hpp"
#include "self/body_shape.hpp"
#include "self/body_sliders.hpp"
#include "self/borrowed_clothes.hpp"
#include "self/character_size.hpp"
#include "self/condition.hpp"
#include "self/custom_clothes.hpp"
#include "self/face_editor.hpp"
#include "self/model.hpp"
#include "self/self.hpp"
#include "self/wardrobe.hpp"
#include "settings/game_tab.hpp"
#include "settings/settings.hpp"
#include "spooner/around.hpp"
#include "spooner/made.hpp"
#include "spooner/peds.hpp"
#include "spooner/spooner.hpp"
#include "stats/character.hpp"
#include "stats/stats.hpp"
#include "style/style.hpp"
#include "teleport/collectibles.hpp"
#include "teleport/teleport.hpp"
#include "vehicle/custom_cars.hpp"
#include "vehicle/disguise.hpp"
#include "vehicle/garage.hpp"
#include "vehicle/handling.hpp"
#include "vehicle/part_check.hpp"
#include "vehicle/personal.hpp"
#include "vehicle/plate.hpp"
#include "vehicle/size.hpp"
#include "vehicle/stance.hpp"
#include "vehicle/theft.hpp"
#include "vehicle/tuning.hpp"
#include "vehicle/tyre_smoke.hpp"
#include "vehicle/ufo.hpp"
#include "vehicle/vehicle.hpp"
#include "wanted/wanted.hpp"
#include "weapon/crosshair.hpp"
#include "weapon/flamethrower.hpp"
#include "weapon/gear.hpp"
#include "weapon/no_limits.hpp"
#include "weapon/quiet_explosions.hpp"
#include "weapon/recoil.hpp"
#include "weapon/special_bullets.hpp"
#include "weapon/weapon.hpp"
#include "world/blood.hpp"
#include "world/density.hpp"
#include "world/disasters.hpp"
#include "world/fans.hpp"
#include "world/gore.hpp"
#include "world/ped_chaos.hpp"
#include "world/purge.hpp"
#include "world/snow.hpp"
#include "world/world.hpp"
#include "world/zombies.hpp"
#include "xyral/powers.hpp"
#include "xyral/xyral.hpp"

#include "ol/ol.hpp"

/* The first page and the features in use. To add or remove a menu, edit the two lists below. */

using namespace ol;

namespace {

constexpr Item items[] = {
    Submenu("Vexx Menu", xyralPage).icon(icons::bolt),
    Submenu("LINK", onlinePage).icon(icons::person),
    Submenu("Self Menu", selfPage).icon(icons::heart),
    Submenu("Vehicles Menu", vehiclePage).icon(icons::car),
    Submenu("Weapons Menu", weaponPage).icon(icons::gun),
    Submenu("Police Menu", wantedPage).icon(icons::policeStation),
    Submenu("People & Objects Menu", peoplePage).icon(icons::people),
    Submenu("World Menu", worldPage).icon(icons::umbrella),
    Submenu("Teleport Menu", teleportPage).icon(icons::pin),
    Submenu("Camera & HUD Menu", miscPage).icon(icons::cctv),
    Submenu("Settings Menu", settingsPage).icon(icons::toolbox),
};

constexpr Page mainPage = {.title = "Main Menu", .items = items};

/* clang-format off */
const Feature *const features[] = {
    &onlineFeature,
    &serverSettingsFeature,
    &adminFeature,
    &voiceFeature,
    &joinFeature,
    &serversFeature,
    &looksFeature,
    &myLooksFeature,
    &movedRowsFeature,
    &liveThemeFeature,
    &tagFeature,
    &rouletteFeature,
    &modesFeature,
    &speedBombFeature,
    &heatCheckFeature,
    &driftPointsFeature,
    &repoManFeature,
    &rideSwapFeature,
    &midasFeature,
    &moneyRainFeature,
    &performanceFeature,
    &raceFeature,
    &rewindFeature,
    &stopTimeFeature,
    &portalsFeature,
    &photoFeature,
    &selfFeature,
    &bodyFeature,
    &consumablesFeature,
    &movementFeature,
    &abilitiesFeature,
    &lookFeature,
    &possessFeature,
    &characterSizeFeature,
    &modelFeature,
    &wardrobeFeature,
    &customClothesFeature,
    &borrowed::feature,
    &bodyShapeFeature,
    &bodySlidersFeature,
    &faceEditorFeature,
    &stealthFeature,
    &forcefieldFeature,
    &conditionFeature,
    &hungerFeature,
    &jetpackFeature,
    &statsFeature,
    &characterFeature,
    &wantedFeature,
    &scriptsFeature,
    &xmlFeature,
    &pcModsFeature,
    &spawnFeature,
    &customCarsFeature,
    &partCheckFeature,
    &controlsFeature,
    &protectionFeature,
    &theftFeature,
    &uprightFeature,
    &handlingFeature,
    &stanceFeature,
    &sizeFeature,
    &personalFeature,
    &plateFeature,
    &tuningFeature,
    &extrasFeature,
    &tyreSmokeFeature,
    &drivingFeature,
    &ufoFeature,
    &disguiseFeature,
    &teleportFeature,
    &collectiblesFeature,
    &heightFeature,
    &toVehiclesFeature,
    &placesFeature,
    &buildingsFeature,
    &mapLocationsFeature,
    &weaponFeature,
    &giveFeature,
    &gear::feature,
    &bulletsFeature,
    &aimbotFeature,
    &recoilFeature,
    &quietExplosionsFeature,
    &specialBulletsFeature,
    &flamethrowerFeature,
    &crosshairFeature,
    &gunModesFeature,
    &inventoryFeature,
    &editorFeature,
    &funGunsFeature,
    &shootFeature,
    &noLimitsFeature,
    &timeFeature,
    &tornadoFeature,
    &hurricaneFeature,
    &earthquakeFeature, /* after the others, as it shakes the camera for them */
    &weatherFeature,
    &snowFeature,
    &waterFeature,
    &skyFeature,
    &trafficFeature,
    &densityFeature,
    &clearFeature,
    &chaosFeature,
    &goreFeature,
    &bloodFeature,
    &fansFeature,
    &purgeFeature, /* before the fights and the lights */
    &pedChaosFeature,
    &pedGodFeature,
    &worldFeature,
    &locksFeature,
    &bodycamFeature, /* before those that change the picture for it */
    &filmLooksFeature,
    &viewFeature,
    &cameraFeature,
    &droneFeature,
    &playerCameraFeature,
    &effectsFeature,
    &cleanPictureFeature,
    &graphicsFeature,
    &gameTabFeature,
    &coloursFeature,
    &crashCameraFeature,
    &nightGogglesFeature,
    &wireframeFeature,
    &miscFeature,
    &radioFeature,
    &overlayFeature,
    &mapFeature,
    &areaNamesFeature,
    &minimapShapeFeature,
    &espFeature,
    &inspectorFeature,
    &nearbyPeopleFeature,
    &nearbyVehiclesFeature,
    &nearbyObjectsFeature,
    &missionsFeature,
    &quickEventsFeature,
    &skipScenesFeature,
    &spoonerFeature,
    &aroundFeature,
    &madeFeature,
    &flightFeature,
    &punchFeature,
    &pedsFeature,
    &particlesFeature,
    &animationsFeature,
    &behaviourFeature,
    &pairedFeature,
    &zombiesFeature,
    &bodyguardFeature,
    &otherPedsFeature,
    &playerActionsFeature,
    &convoyFeature,
    &chauffeurFeature,
    &guardLooksFeature,
    &companionsFeature,
    &hotkeysFeature,
    &quickWheelFeature,
    &garageFeature, /* last, as its settings take the most room */
};
/* clang-format on */

} // namespace

const MenuDefinition ol::menuDefinition = {.firstPage = mainPage, .features = features, .settingsTab = &gameTab};
