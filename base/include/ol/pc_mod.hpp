#pragma once

#include "ol/types.hpp"

/*
 * Runs mods that were made for the PC version of the game: .asi and .dll files. The processor is the same, so their
 * code can run here, with functions of our own in place of those of Windows. What draws or changes the game through
 * places in the PC version cannot work.
 *
 * Each mod has stacks of its own and may wait in the middle of its work, as it would in a thread. All of it runs in
 * runPcMods(), one after the other.
 */

/* How Windows passes arguments. Every function that a mod calls or gives us needs it. */
#define OL_PC __attribute__((ms_abi))

namespace ol {

enum class PcModSupport : uint8_t {
    Ready,
    HiddenCode, /* a copy of the game that takes no more code */
    NoRoom,     /* there was no mod in the folder when the menu started, or not enough memory */
};
PcModSupport pcModSupport();

struct PcFunction {
    const char *name;
    const void *address; /* of an OL_PC function */
};

/* In a list of functions: pcFunction("scriptWait", scriptWait) */
template <typename Function> PcFunction pcFunction(const char *name, Function *function) {
    return {.name = name, .address = reinterpret_cast<const void *>(function)};
}

/* The functions of the script hook that mods ask for by name, beside those of Windows. Call it before the first mod
 * starts. */
void setPcHook(List<const PcFunction> functions);

inline constexpr int32_t mostPcMods = 16; /* that run at once */
inline constexpr int32_t noPcMod = -1;

/* Memory for the file of a mod, or nullptr. */
uint8_t *takePcMemory(size_t size);
void freePcMemory(uint8_t *memory);

/* Starts a mod from its file, which is not needed any more after this. Returns its number, or noPcMod and says why. */
int32_t startPcMod(const char *fileName, List<const uint8_t> file, List<char> problem);

/* It ends where it is, and everything that it had in memory is gone. */
void stopPcMod(int32_t mod);

/* Why it stopped by itself, or "" while it runs. It has to be stopped after that too. */
const char *problemOfPcMod(int32_t mod);

/* Lets all of them go on until they wait. The time is in milliseconds. */
void runPcMods(int64_t clock);

/* Something for a mod to do in the next frame, on its own stack. Returns false when it has too much to do. */
struct PcJob {
    void (*work)(const PcJob &job) = nullptr;
    const void *function = nullptr;
    uint64_t values[7] = {};
};
bool addPcJob(int32_t mod, const PcJob &job);

/* --- The keyboard that mods see ----------------------------------------------------------------- */

inline constexpr int32_t pcKeyCount = 256; /* the codes of Windows, such as 0x70 for F1 */
void setPcKey(int32_t key, bool isDown);
bool isPcKeyDown(int32_t key);

/* The controller, as a PC sees one of an Xbox. */
struct PcPad {
    uint16_t buttons;
    uint8_t leftTrigger;
    uint8_t rightTrigger;
    int16_t sticks[4]; /* left and right; up is positive */
};
PcPad pcPad();

/* --- For functions that a mod calls -------------------------------------------------------------- */

using PcMain = void OL_PC(void *data);

/* The one that calls. */
int32_t callingPcMod();
const char *nameOfPcMod(int32_t mod); /* of its file */

/* Another thread for it. Returns its number, or 0. */
uint32_t addPcThread(int32_t mod, PcMain *main, void *data);

/* Lets the game go on for at least so long, or for one frame. */
void waitInPcMod(uint32_t milliseconds);

/* Ends the mod that calls. */
[[noreturn]] void failPcMod(const char *problem);

/* The game's functions need more room than a mod's stack has. The work must not wait. */
void callOnGameStack(void (*work)(void *data), void *data);

template <typename Work> void onGameStack(const Work &work) {
    callOnGameStack([](void *data) { (*static_cast<const Work *>(data))(); }, const_cast<Work *>(&work));
}

/* The function of the game with this id, or nullptr. */
void *findGameNative(uint64_t id);
int32_t countGameNatives();

/* The settings that a mod has next to it: name.ini for name.asi. They are read before it starts. */
const char *findPcSetting(int32_t mod, const char *section, const char *key);
/* Saved a moment later. */
bool setPcSetting(int32_t mod, const char *section, const char *key, const char *value);

} // namespace ol
