#pragma once

#include "common/fixed_list.hpp"
#include "common/spawned.hpp"
#include "ol/lua.hpp"
#include "ol/ol.hpp"

/* What the files in this folder share. */

namespace scripts {

inline constexpr int32_t most = ol::ScriptFiles::most;
inline constexpr int32_t mostRunning = 16;
inline constexpr size_t mostMemory = 0x100000; /* of one script */
inline constexpr int32_t mostThreads = 32;     /* of one script */

/* --- One script (manager.cpp) --------------------------------------------------------------------- */

/* A function of a script that goes on while the game runs, with Wait() in between. */
struct Thread {
    lua_State *state = nullptr;
    int place = 0;          /* in the registry, which keeps it alive */
    int32_t arguments = 0;  /* on its stack, for the first time it runs */
    int64_t wakeAt = 0;     /* on the clock of the scripts */
    uint32_t number = 0;    /* no other one ever has it */
    bool isWaiting = false; /* for something that is being made */
    bool isMade = false;
    bool isDone = false;
    ol::Entity made;
};

/* What a script changed about the player, to undo when it ends. */
struct PlayerChanges {
    bool isInvincible = false;
    bool isFrozen = false;
    bool isHidden = false;
    bool isOnDuty = false; /* nothing they do is a crime, and the police leave them alone */
    bool isShown = false;  /* from the front, as in the wardrobe */
};

struct Script {
    char name[ol::ScriptFiles::nameSize] = {}; /* of the file, without its ending */
    char title[48] = {};                       /* what the menu calls it */
    char problem[160] = {};                    /* the last one, or "" */
    bool isThere = false;                      /* or else this place is free */
    bool isOn = false;
    bool hasFailed = false; /* it is on but does not run, until it is switched on again or changed */
    bool wantsStop = false;
    int32_t file = 0; /* in ScriptFiles */
    uint64_t contents = 0;
    uint32_t run = 0; /* goes up with each start */
    int32_t errors = 0;
    int64_t startedAt = 0;
    lua_State *state = nullptr; /* while it does not run */
    FixedList<Thread, mostThreads> threads;
    Spawned<ol::Entity, 64> entities;
    PlayerChanges changes;
};

/* A script keeps its place for as long as its file is there. */
extern Script all[most];
int32_t placeOf(const Script &script);

/* The one that a function was called by. */
Script &scriptOf(lua_State *state);

/* Milliseconds that the player was in control. */
int64_t now();

bool isRunning(const Script &script);
void stop(Script &script);

/* As if the player had switched it. */
void setOn(Script &script, bool on);

/* Starts it from the beginning, also after a problem. */
void startAgain(Script &script);

/* Says on the screen and on its page what went wrong. */
void report(Script &script, const char *problem);

/* Starts the function on top of the stack as a thread, with the values below it. For use inside of runLua only. */
void startThread(lua_State *state, int32_t arguments, int64_t delay = 0);

/* The thread that runs right now. An error for a coroutine that the script made by itself. */
Thread &currentThread(lua_State *state);

/* Lets the thread wait until finishWaiting() gets its number. To be returned by a function. */
int waitForMade(lua_State *state);
/* Returns false when nobody waits for it any more. */
bool finishWaiting(Script &script, uint32_t run, uint32_t thread, const ol::Entity &made);

/* Calls the handlers of an event. `push` puts what they get on the stack, and returns how many values that is. */
using PushValues = int (*)(lua_State *state, const void *data);
void callHandlers(Script &script, const char *event, PushValues push, const void *data);

/* Calls a function that luaL_ref gave a place. */
void callFunction(Script &script, int place, PushValues push, const void *data);

/* --- What scripts can call ------------------------------------------------------------------------- */

/* Each adds its functions to a new program. */
void addBasics(lua_State *state);   /* basics.cpp */
void addMenu(lua_State *state);     /* rows.cpp */
void addEntities(lua_State *state); /* entities.cpp */
void addWorld(lua_State *state);    /* world.cpp */
void addPlayer(lua_State *state);   /* player.cpp */
void addScreen(lua_State *state);   /* screen.cpp */
void addPictures(lua_State *state); /* ui.cpp */
void addDuty(lua_State *state);     /* duty.cpp, after the others, as it adds to theirs */
void addUniform(lua_State *state);  /* uniform.cpp, after the others, too */

/* A table with these functions as a global one. */
void addTable(lua_State *state, const char *name, const luaL_Reg *functions);

/* --- Values ---------------------------------------------------------------------------------------- */

void pushVector(lua_State *state, const ol::Vec3 &vector);
/* A vector3 or something in the world. Anything else is an error. */
ol::Vec3 checkPlace(lua_State *state, int index);
/* The same without the limits of the world. */
ol::Vec3 checkVector(lua_State *state, int index);

/* nil when it is not there. */
void pushEntity(lua_State *state, const ol::Entity &entity);
ol::Entity checkEntity(lua_State *state, int index);
bool isEntity(lua_State *state, int index);

/* A person or a vehicle, or an error for anything else. Empty for one that is gone. */
ol::Person personAt(lua_State *state, int index);
ol::Vehicle vehicleAt(lua_State *state, int index);
/* More functions for what is in the world. */
void addEntityMethods(lua_State *state, const luaL_Reg *functions);

/* On or off; on when nothing is said. */
bool switchAt(lua_State *state, int index);

/* A number between two others. Numbers beyond them become the nearest one. */
float checkNumber(lua_State *state, int index, float min, float max);
float numberOr(lua_State *state, int index, float value, float min, float max);
int32_t checkInteger(lua_State *state, int index, int32_t min, int32_t max);
int32_t integerOr(lua_State *state, int index, int32_t value, int32_t min, int32_t max);
/* 0xRRGGBB */
uint32_t colorOr(lua_State *state, int index, uint32_t color);

/* Which one of some names a text is, or an error that lists them. The names end with nullptr. */
int32_t checkName(lua_State *state, int index, const char *const *names, const char *otherwise = nullptr);

/* By its name in the menu, or a part of it. An error when there is none. */
ol::Weapon checkWeapon(lua_State *state, int index);
/* Somebody the game does not have is no error, as only the game knows all of them. */
uint64_t checkPersonModel(lua_State *state, int index);

/* Degrees as the game counts them: 0 is north and 90 is west. */
ol::Vec3 directionOf(float heading);
float headingOf(const ol::Vec3 &direction);

/* Whether two texts are the same but for capital letters, and whether one is somewhere in the other. */
bool isSameName(const char *a, const char *b);
bool hasInside(const char *text, const char *part);

/* --- Rows of the menu (rows.cpp) ------------------------------------------------------------------- */

inline constexpr int32_t mostRows = 160;        /* of all scripts */
inline constexpr int32_t mostRowsOfScript = 40; /* of one */

/* Tells the script what the player did with its rows. */
void updateRows(Script &script);
void removeRows(const Script &script);
/* Writes them as items, and returns how many. */
int32_t writeRows(const Script &script, ol::List<ol::Item> out);

/* --- Things in the world (world.cpp) --------------------------------------------------------------- */

/* Every frame. */
void updateWorld();
/* What a script left there. */
void clearWorld(Script &script);
/* For a game that starts from the beginning. */
void resetWorld();

/* --- Pictures (ui.cpp) ------------------------------------------------------------------------------ */

/* Every frame. */
void updatePictures();
/* What a script shows. */
void removePicture(const Script &script);
/* On the render thread: each time the game draws its HUD, and when the HUD went. */
void renderPictures();
void forgetPictures();

/* --- Jobs (duty.cpp) -------------------------------------------------------------------------------- */

/* Every frame. */
void updateDuty();
/* Sirens and what else a script switched on. */
void endDuty(Script &script);

/* --- Clothes and gear (uniform.cpp) ------------------------------------------------------------------ */

/* The camera that shows the player, and gear that is on its way. */
void endUniform(Script &script);

/* --- The pages (page.cpp) -------------------------------------------------------------------------- */

/* The rows of a script, or the list of scripts, are not as they were. */
void changePages();
/* Every frame. */
void updatePages();

/* --- What scripts keep (basics.cpp) ---------------------------------------------------------------- */

extern char kept[6000];

} // namespace scripts
