#include "pcmods/mod.hpp"

/* The functions that ViceHook gives to its mods, by the header that its authors share for that (ViceHook, MIT licence):
 * scripts, natives, keys, settings and notes. This is our own code, for this console. Functions of the hook that are
 * not here do nothing and return 0. */

using namespace ol;

namespace pcMods {

namespace {

constexpr int32_t yes = 1;
constexpr int32_t no = 0;

/* --- Scripts ------------------------------------------------------------------------------------------ */

using Main = void OL_PC();

void OL_PC runScript(void *data) {
    reinterpret_cast<Main *>(data)();
}

void OL_PC scriptRegister(void * /*module*/, Main *main) {
    if (main) {
        addPcThread(callingPcMod(), runScript, reinterpret_cast<void *>(main));
    }
}

void OL_PC scriptUnregister(void * /*module*/) {} /* it only asks for that at its end */

void OL_PC scriptWait(uint32_t milliseconds) {
    waitInPcMod(milliseconds);
}

void OL_PC unloadHandlerRegister(void * /*module*/, Main *handler) {
    if (handler) {
        caller().endHandlers.add(reinterpret_cast<const void *>(handler));
    }
}

/* --- Natives ------------------------------------------------------------------------------------------- */

constexpr int32_t mostArguments = 32;
constexpr int32_t mostResults = 16;

/* No mod waits between these three. */
uint64_t wanted;
NativeSlot arguments[mostArguments];
int32_t argumentCount;
NativeSlot results[mostResults];

void OL_PC nativeInit(uint64_t id) {
    wanted = id;
    argumentCount = 0;
}

void OL_PC nativePush64(uint64_t value) {
    if (argumentCount < mostArguments) {
        arguments[argumentCount++].u = value;
    }
}

/* Each is only written down once. */
void noteMissing(uint64_t id) {
    static FixedList<uint64_t, 64> noted;
    if (noted.has(id) || !noted.add(id)) {
        return;
    }
    char line[128];
    log(TextWriter(line).append("[mods] this version of the game has no native ", Hex{id}).text());
}

uint64_t *OL_PC nativeCall() {
    for (NativeSlot &result : results) {
        result.u = 0;
    }
    if (auto *const handler = reinterpret_cast<NativeHandler *>(findGameNative(wanted))) {
        onGameStack([handler] {
            NativeContext context = {
                .args = arguments, .result = results, .argumentCount = argumentCount, .reserved = {}};
            handler(&context);
        });
    } else {
        noteMissing(wanted);
    }
    return &results[0].u;
}

int32_t OL_PC nativeExists(uint64_t id) {
    return findGameNative(id) ? yes : no;
}

int32_t OL_PC getNativeCount() {
    return countGameNatives();
}

/* --- Keys and the controller ----------------------------------------------------------------------------- */

void OL_PC keyboardHandlerRegister(const void *handler) {
    if (handler && !caller().keyHandlers.has(handler)) {
        caller().keyHandlers.add(handler);
    }
}

void OL_PC keyboardHandlerUnregister(const void *handler) {
    auto &handlers = caller().keyHandlers;
    for (int32_t i = handlers.size() - 1; i >= 0; i--) {
        if (handlers[i] == handler) {
            handlers.remove(i);
        }
    }
}

int32_t OL_PC keyIsDown(int32_t key) {
    return isPcKeyDown(key) ? yes : no;
}

int32_t OL_PC getPadState(PcPad *out) {
    *out = pcPad();
    return yes;
}

int32_t OL_PC getPadKind() {
    constexpr int32_t playStation = 2;
    return playStation;
}

/* The letter or digit of a key, as nobody types capital letters here. */
int32_t OL_PC keyToText(uint32_t key, char *out, int32_t size) {
    constexpr uint32_t toSmall = 0x20;
    const bool isLetter = key >= 'A' && key <= 'Z';
    const bool isPlain = key == ' ' || (key >= '0' && key <= '9');
    if (size > 0) {
        out[0] = '\0';
    }
    if (size > 1 && (isLetter || isPlain)) {
        out[0] = static_cast<char>(isLetter ? key + toSmall : key);
        out[1] = '\0';
    }
    return isLetter || isPlain ? 1 : 0;
}

int32_t OL_PC inputClaim() {
    static int32_t last;
    return ++last;
}

/* --- Settings ----------------------------------------------------------------------------------------------- */

int32_t copyOut(const char *text, char *out, int32_t size) {
    if (out && size > 0) {
        copyText(out, static_cast<size_t>(size), text, textLength(text));
    }
    return static_cast<int32_t>(textLength(text));
}

const char *setting(const char *section, const char *key) {
    return key ? findPcSetting(callingPcMod(), section, key) : nullptr;
}

int32_t OL_PC configGetInt(const char *section, const char *key, int32_t otherwise) {
    const char *const text = setting(section, key);
    int64_t number = 0;
    if (!text) {
        return otherwise;
    }
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        constexpr int64_t sixteen = 16;
        constexpr int64_t ten = 10;
        for (const char *at = text + 2; *at != '\0'; at++) {
            const char small = *at >= 'A' && *at <= 'F' ? static_cast<char>(*at - 'A' + 'a') : *at;
            const bool isDigit = small >= '0' && small <= '9';
            if (!isDigit && (small < 'a' || small > 'f')) {
                return otherwise;
            }
            number = (number * sixteen) + (isDigit ? small - '0' : small - 'a' + ten);
        }
        return static_cast<int32_t>(number);
    }
    return parseInteger(text, textLength(text), number) ? static_cast<int32_t>(number) : otherwise;
}

float OL_PC configGetFloat(const char *section, const char *key, float otherwise) {
    const char *const text = setting(section, key);
    float number = 0.0F;
    return text && parseFloat(text, textLength(text), number) ? number : otherwise;
}

int32_t OL_PC configGetBool(const char *section, const char *key, int32_t otherwise) {
    static constexpr const char *onNames[] = {"1", "true", "on", "yes"};
    static constexpr const char *offNames[] = {"0", "false", "off", "no"};
    const char *const text = setting(section, key);
    if (!text) {
        return otherwise;
    }
    char small[8] = {};
    copyText(small, text);
    for (char &letter : small) {
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
    }
    for (int32_t i = 0; i < count(onNames); i++) {
        if (sameText(small, onNames[i]) || sameText(small, offNames[i])) {
            return sameText(small, onNames[i]) ? yes : no;
        }
    }
    return otherwise;
}

int32_t OL_PC configGetString(const char *section, const char *key, const char *otherwise, char *out, int32_t size) {
    const char *const text = setting(section, key);
    if (!text && !otherwise) {
        return -1;
    }
    return copyOut(text ? text : otherwise, out, size);
}

int32_t OL_PC configSet(const char *section, const char *key, const char *value) {
    return key && setPcSetting(callingPcMod(), section, key, value) ? yes : no;
}

/* Of files with another name than the mod's own there is nothing to see. */
int32_t OL_PC configGetStringIn(const char * /*path*/, const char * /*section*/, const char * /*key*/,
                                const char *otherwise, char *out, int32_t size) {
    return otherwise ? copyOut(otherwise, out, size) : -1;
}

/* --- About this hook ------------------------------------------------------------------------------------------ */

/* What mods compare with: the PC version that they are made for, and the hook that has all the functions here. */
uint32_t OL_PC getGameVersion() {
    return 1794606036;
}

int32_t OL_PC getGameBuildName(char *out, int32_t size) {
    return copyOut("Xbox Series 1.0.2.1", out, size);
}

uint32_t OL_PC getHookVersion() {
    return 0x002500;
}

int32_t OL_PC getHookFeature(const char *name) {
    return name && hasFunction(name) ? yes : no;
}

int32_t OL_PC getLayerName(char *out, int32_t size) {
    return copyOut("Vexx on PlayStation 5", out, size);
}

int32_t OL_PC emptyText(char *out, int32_t size) {
    return copyOut("", out, size);
}

int32_t OL_PC gameInView() {
    return yes;
}

/* Mods only run while the player is in control, so none of its bits is on. */
uint32_t OL_PC gameState(uint32_t *known) {
    constexpr uint32_t loading = 1;
    constexpr uint32_t pauseMenu = 16;
    constexpr uint32_t paused = 32;
    if (known) {
        *known = loading | pauseMenu | paused;
    }
    return 0;
}

void OL_PC logLine(const char *text) {
    if (text) {
        say(text);
    }
}

int32_t OL_PC modLog(const char *text) {
    logLine(text);
    return text ? yes : no;
}

/* --- Memory --------------------------------------------------------------------------------------------------- */

/* Places in the PC version are other ones here. Reading what a native returned is fine; writing is not. */
int32_t OL_PC memRead(const void *address, void *out, uint64_t size) {
    constexpr uint64_t mostAtOnce = 0x100000;
    const auto place = reinterpret_cast<uintptr_t>(address);
    if (!out || size == 0 || size > mostAtOnce || !memory::isReadable(place, size) || !memory::isMapped(place, size)) {
        return no;
    }
    return memory::readBytes(place, out, size) ? yes : no;
}

} // namespace

Functions scriptFunctions() {
    static const PcFunction all[] = {
        pcFunction("scriptRegister", scriptRegister),
        pcFunction("scriptRegisterAdditionalThread", scriptRegister),
        pcFunction("scriptUnregister", scriptUnregister),
        pcFunction("scriptWait", scriptWait),
        pcFunction("unloadHandlerRegister", unloadHandlerRegister),
        pcFunction("nativeInit", nativeInit),
        pcFunction("nativePush64", nativePush64),
        pcFunction("nativeCall", nativeCall),
        pcFunction("nativeExists", nativeExists),
        pcFunction("getNativeCount", getNativeCount),
        pcFunction("keyboardHandlerRegister", keyboardHandlerRegister),
        pcFunction("keyboardHandlerUnregister", keyboardHandlerUnregister),
        pcFunction("keyIsDown", keyIsDown),
        pcFunction("keyToText", keyToText),
        pcFunction("getPadState", getPadState),
        pcFunction("getPadKind", getPadKind),
        pcFunction("inputClaim", inputClaim),
        pcFunction("configGetInt", configGetInt),
        pcFunction("configGetFloat", configGetFloat),
        pcFunction("configGetBool", configGetBool),
        pcFunction("configGetString", configGetString),
        pcFunction("configSet", configSet),
        pcFunction("configGetStringIn", configGetStringIn),
        pcFunction("getGameVersion", getGameVersion),
        pcFunction("getGameBuildName", getGameBuildName),
        pcFunction("getHookVersion", getHookVersion),
        pcFunction("getHookFeature", getHookFeature),
        pcFunction("getHookBuild", getLayerName),
        pcFunction("getLayerName", getLayerName),
        pcFunction("getLogPath", emptyText),
        pcFunction("gameInView", gameInView),
        pcFunction("gameState", gameState),
        pcFunction("logLine", logLine),
        pcFunction("modLog", modLog),
        pcFunction("memRead", memRead),
    };
    return all;
}

bool hasFunction(const char *name) {
    const Functions lists[] = {scriptFunctions(), worldFunctions(), screenFunctions(), pageFunctions()};
    for (const Functions &list : lists) {
        for (const PcFunction &function : list) {
            if (sameText(function.name, name)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace pcMods
