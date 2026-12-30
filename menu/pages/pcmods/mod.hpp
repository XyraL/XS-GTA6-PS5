#pragma once

#include "common/fixed_list.hpp"
#include "common/spawned.hpp"
#include "ol/ol.hpp"
#include "ol/pc_mod.hpp"

/* What the files in this folder share. */

namespace pcMods {

inline constexpr int32_t most = 32; /* files */

/* --- One file (manager.cpp) ------------------------------------------------------------------------ */

struct File {
    char name[ol::longestFileName + 1] = {};
    char label[ol::longestFileName + 1] = {}; /* without its ending */
    char problem[160] = {};                   /* the last one, or "" */
    bool isOn = false;                        /* what the player wants */
    int32_t mod = ol::noPcMod;                /* while it runs */
};

extern FixedList<File, most> files;

/* As if the player had switched it. */
void setOn(File &file, bool on);
void lookForFiles();

/* What a mod that runs has told us. */
struct Running {
    bool isUsed = false;
    bool isStopping = false;
    bool isReady = false; /* to be stopped */
    int64_t stopAt = 0;
    FixedList<const void *, 4> keyHandlers;
    FixedList<const void *, 4> endHandlers;
    Spawned<ol::Entity, 64> made;
};

/* Of the mod whose code runs right now. */
Running &caller();
extern Running running[ol::mostPcMods];

/* Milliseconds that the player was in control. */
int64_t now();

/* The last thing that a mod said. */
extern char message[160];
void say(const char *text);

/* --- Keys (keys.cpp) --------------------------------------------------------------------------------- */

extern ol::Page keysPage;

/* Tells all mods that a key goes down or up. */
void sendKey(int32_t key, bool isDown);
void updateKeys();
void releaseKeys();

inline constexpr const char *padModeNames[] = {"Off", "Arrow keys", "Number pad", nullptr};
extern int32_t padMode;

/* --- The functions of ViceHook --------------------------------------------------------------------------- */

using Functions = ol::List<const ol::PcFunction>;
Functions scriptFunctions(); /* hook.cpp */
Functions worldFunctions();  /* hook_world.cpp */
Functions screenFunctions(); /* hook_screen.cpp */
Functions pageFunctions();   /* hook_pages.cpp */
bool hasFunction(const char *name);

/* Lines at the bottom of the screen, every frame. */
void drawLines();
void clearLines();

/* --- Pages that mods made (hook_pages.cpp) ------------------------------------------------------------------ */

inline constexpr int32_t mostPages = 24;
/* nullptr when it is not the mod's, or when another page leads to it. */
const ol::Page *pageOf(int32_t mod, int32_t index);
void updatePages(int32_t mod);
void removePages(int32_t mod);

/* The list of mods is not as it was. */
void changeList();

} // namespace pcMods
