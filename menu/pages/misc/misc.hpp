#pragma once

#include "ol/ol.hpp"

extern const ol::Page miscPage; /* Camera & HUD Menu */
extern const ol::Page missionsMenuPage;
extern const ol::Feature miscFeature;

/* Missions: what the game says about each of them, and doing one again */
extern const ol::Page missionsPage;
extern const ol::Feature missionsFeature;

/* Holds the button that skips a cutscene. */
extern bool skipsScenes;
extern const ol::Feature skipScenesFeature;

inline constexpr auto skipSceneNeeds =
    ol::listOf<menu::natives::buttonHold, menu::natives::gameCameraShown, menu::natives::playerHasControl>;

/* Does what the game asks for in the middle of a scene, such as pressing a button many times. */
extern bool quickEventAssist;
extern const ol::Feature quickEventsFeature;

inline constexpr auto quickEventNeeds =
    ol::listOf<menu::natives::buttonHold, menu::addresses::buttonPrompts, menu::addresses::scenePrompt,
               menu::addresses::stickPrompts, menu::addresses::buttonNames, menu::addresses::buttonNamesLock,
               ol::addresses::inventoryLock, ol::addresses::lockEnter, ol::addresses::lockLeave>;

/* Overlay Menu: the frame rate beside the minimap. */
extern const ol::Page overlayPage;
extern const ol::Feature overlayFeature;
int32_t frameRateNow(); /* pictures per second, or 0 when it is not known yet */

/* Radio Menu: in vehicles, and through headphones on foot */
extern const ol::Page radioPage;
extern const ol::Feature radioFeature;

/* Map Menu: the minimap and the undiscovered part of the map */
extern const ol::Page mapPage;
extern const ol::Feature mapFeature;

/* ESP Menu: marks people and vehicles around the player */
extern const ol::Page espPage;
extern const ol::Feature espFeature;

/* Inspector Menu: what something in the world is */
extern const ol::Page inspectorPage;
extern const ol::Feature inspectorFeature;
ol::Entity inspectedEntity(); /* or an empty one */

/* Camera: other views on the player */
extern const ol::Page cameraPage;
extern const ol::Feature cameraFeature;

/* Player Camera: field of view, first person and the camera behind vehicles */
extern const ol::Page playerCameraPage;
extern const ol::Feature playerCameraFeature;

/* Only one of the views is on at a time. */
void chooseView(const ol::Item &item);

inline constexpr auto cameraNeeds =
    ol::listOf<menu::natives::cameraCreate, menu::natives::cameraDestroy, menu::natives::cameraRender,
               menu::natives::cameraActivate, menu::natives::cameraSetPosition, ol::natives::cameraPosition,
               ol::addresses::cameraForward>;

/* Looks at the player from the front. The right stick turns and zooms. */
extern bool wardrobeCam;

inline constexpr ol::Item wardrobeCamItem =
    ol::Toggle("Wardrobe cam (right stick)", wardrobeCam)
        .onChange(chooseView)
        .needs(ol::needs<cameraNeeds, menu::natives::cameraLookAt, ol::rayNeeds>)
        .about("Shows you from the front; the stick turns the camera and zooms in");

/* Effects Menu: colours and light of the picture */
extern const ol::Page picturePage;
extern const ol::Feature effectsFeature;

inline constexpr auto pictureNeeds =
    ol::listOf<menu::natives::pictureEffectOn, menu::natives::pictureEffectStart, menu::natives::pictureEffectStop,
               menu::natives::pictureEffectSide, menu::natives::pictureEffectStrength>;

/* Clean Picture: takes away what the game puts over the picture */
extern const ol::Page cleanPicturePage;
extern const ol::Feature cleanPictureFeature;
extern bool noVignette;
extern bool noDarkEdges;

/* View & Camera and Screen Effects */
namespace cameraShake {
extern int32_t kind; /* 0 is off */
extern int32_t amount;
extern const char *const names[];
inline constexpr ol::IntRange amountRange = {.min = 1, .max = 30, .step = 1, .initial = 10};
inline constexpr auto needed =
    ol::listOf<menu::natives::cameraShake, menu::natives::cameraShaking, menu::natives::cameraStopShake>;
void stop();
} // namespace cameraShake

extern const ol::Page effectsPage;
extern const ol::Feature viewFeature;

/* The one that the player chose from the list, or 0, and how strong it is in percent. */
uint32_t chosenScreenEffect();
int32_t screenEffectStrength();
void stopScreenEffect();

/* Night vision while the player aims on foot. */
extern bool aimNightVision;

inline constexpr auto effectNeeds =
    ol::listOf<menu::natives::screenEffect, menu::natives::screenEffectStrength, menu::natives::screenEffectClear>;
