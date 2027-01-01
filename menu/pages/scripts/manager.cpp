#include "common/real_time.hpp"
#include "scripts/script.hpp"
#include "scripts/scripts.hpp"

using namespace ol;

namespace scripts {

constinit Script all[most];

namespace {

constexpr int64_t second = 1000;
constexpr int32_t mostErrors = 20; /* of one script, before it is switched off */
constexpr char handlersName[] = "handlers";

float clockSeconds; /* the part of a millisecond that is left over */
int64_t clock;
RealTime realTime;

uint32_t lastThread;
Thread *current; /* the thread that runs right now */

/* --- Settings ---------------------------------------------------------------------------------- */

char namesOn[1200]; /* of the files that are on, with a slash after each */

/* True from a while before the scripts of the last time start until they have run for some time. If the game was closed
 * in between, it is still on the next time, and the scripts wait for the player. */
bool isStarting;

constexpr Setting settings[] = {
    {"scripts_on", namesOn},
    {"scripts_starting", isStarting, false},
    {"scripts_kept", kept},
};

bool wasOn(const char *name) {
    const size_t length = textLength(name);
    for (const char *rest = namesOn; *rest != '\0';) {
        const char *end = rest;
        while (*end != '\0' && *end != '/') {
            end++;
        }
        if (static_cast<size_t>(end - rest) == length && sameBytes(rest, name, length)) {
            return true;
        }
        rest = *end == '/' ? end + 1 : end;
    }
    return false;
}

void saveNames() {
    TextWriter out(namesOn);
    for (const Script &script : all) {
        if (script.isThere && script.isOn) {
            out.append(script.name, '/');
        }
    }
}

/* --- The start of the game ----------------------------------------------------------------------- */

enum class Launch : uint8_t { Waiting, Held, Started };

constexpr int64_t settleTime = 12 * second; /* so that the settings are saved before anything runs */
constexpr int64_t proofTime = 40 * second;  /* and then the scripts seem to be fine */

constexpr int64_t explainTime = 8 * second; /* the menu says something else at first */

Launch launch;
bool hasExplained; /* why they do not start */
bool isFirstUpdate = true;
bool wasReading; /* the folder */

void begin() {
    launch = Launch::Started;
}

void updateLaunch() {
    if (isFirstUpdate) {
        isFirstUpdate = false;
        launch = isStarting ? Launch::Held : Launch::Waiting;
        hasExplained = false;
        isStarting = false;
        ScriptFiles::read();
        return;
    }
    if (launch == Launch::Held && !hasExplained && clock > explainTime) {
        hasExplained = true;
        showHelp("The game closed soon after your scripts started. They stay off until you start them again in "
                 "~b~Vexx Scripts~s~.");
    }
    if (wasReading) {
        return; /* until it is known which scripts there are */
    }
    if (launch == Launch::Waiting) {
        isStarting = isAnyOn();
        if (!isStarting || clock > settleTime) {
            launch = Launch::Started;
        }
    } else if (launch == Launch::Started && isStarting && clock > proofTime) {
        isStarting = false;
    }
}

/* --- The folder ---------------------------------------------------------------------------------- */

uint64_t hashOfContents(List<const char> text) {
    uint64_t hash = 0xcbf29ce484222325;
    for (const char letter : text) {
        hash = (hash ^ static_cast<uint8_t>(letter)) * 0x100000001b3;
    }
    return hash;
}

const char *problemOf(int32_t file) {
    switch (ScriptFiles::problem(file)) {
    case ScriptFiles::Problem::None:
        return "";
    case ScriptFiles::Problem::TooLarge:
        return "The file is larger than 256 KB";
    case ScriptFiles::Problem::NoRoom:
        return "All scripts together are larger than 1 MB";
    case ScriptFiles::Problem::NotReadable:
        return "The file could not be read";
    }
    return "";
}

Script *find(const char *name) {
    for (Script &script : all) {
        if (script.isThere && sameText(script.name, name)) {
            return &script;
        }
    }
    return nullptr;
}

/* There are as many places as files. */
Script *addScript(const char *name) {
    for (Script &script : all) {
        if (!script.isThere) {
            copyText(script.name, name);
            copyText(script.title, name);
            script.problem[0] = '\0';
            script.isThere = true;
            script.isOn = wasOn(name);
            script.hasFailed = false;
            script.errors = 0;
            return &script;
        }
    }
    return nullptr;
}

int32_t counted = -1; /* files at the last time */

/* What is in the folder now. */
void takeFiles() {
    static bool isKnown[most];
    for (bool &known : isKnown) {
        known = false;
    }
    /* First those that are gone, for their places. */
    for (int32_t file = 0; file < ScriptFiles::count(); file++) {
        if (const Script *const script = find(ScriptFiles::name(file))) {
            isKnown[placeOf(*script)] = true;
        }
    }
    for (Script &script : all) {
        if (script.isThere && !isKnown[placeOf(script)]) {
            stop(script);
            script.isThere = false;
        }
    }
    for (int32_t file = 0; file < ScriptFiles::count(); file++) {
        const char *const name = ScriptFiles::name(file);
        Script *script = find(name);
        const bool isNew = script == nullptr;
        script = isNew ? addScript(name) : script;
        if (!script) {
            continue;
        }
        const uint64_t contents = hashOfContents(ScriptFiles::text(file));
        script->file = file;
        if (isNew || contents != script->contents) {
            stop(*script);
            script->contents = contents;
            script->hasFailed = false;
            script->errors = 0;
            copyText(script->problem, problemOf(file));
            script->hasFailed = script->problem[0] != '\0';
        }
        if (isNew && counted >= 0 && !script->isOn) {
            char text[128];
            TextWriter(text).append("New script: ~b~", name, "~s~. Switch it on in Vexx Scripts.");
            showHelp(text);
        }
    }
    counted = ScriptFiles::count();
    changePages();
}

void updateFolder() {
    const bool isReading = ScriptFiles::isReading();
    if (wasReading && !isReading) {
        takeFiles();
    } else if (!isReading && ScriptFiles::haveChanged()) {
        ScriptFiles::read();
    }
    wasReading = ScriptFiles::isReading();
}

/* --- Starting and stopping ------------------------------------------------------------------------ */

int32_t countRunning() {
    int32_t running = 0;
    for (const Script &script : all) {
        running += isRunning(script) ? 1 : 0;
    }
    return running;
}

int addFunctions(lua_State *state) {
    lua_newtable(state);
    lua_setfield(state, LUA_REGISTRYINDEX, handlersName);
    addBasics(state);
    addEntities(state);
    addMenu(state);
    addWorld(state);
    addPlayer(state);
    addScreen(state);
    addPictures(state);
    addDuty(state);
    addUniform(state);
    return 0;
}

int load(lua_State *state) {
    const Script &script = scriptOf(state);
    const List<const char> text = ScriptFiles::text(script.file);
    char name[sizeof script.name + 1];
    TextWriter(name).append('=', script.name);
    if (luaL_loadbufferx(state, text.size() > 0 ? text.begin() : "", static_cast<size_t>(text.size()), name, "t") !=
        LUA_OK) {
        return lua_error(state);
    }
    startThread(state, 0);
    return 0;
}

void fail(Script &script, const char *problem) {
    script.hasFailed = true;
    report(script, problem);
    stop(script);
}

void start(Script &script) {
    if (countRunning() >= mostRunning) {
        fail(script, "Only 16 scripts can run at once");
        return;
    }
    script.state = openLua(mostMemory);
    if (!script.state) {
        fail(script, "There is not enough memory for one more script");
        return;
    }
    *static_cast<Script **>(lua_getextraspace(script.state)) = &script;
    script.run++;
    script.wantsStop = false;
    script.startedAt = clock;
    script.changes = {};
    copyText(script.title, script.name);
    char error[sizeof script.problem];
    if (!runLua(script.state, addFunctions, nullptr, error) || !runLua(script.state, load, nullptr, error)) {
        fail(script, error);
        return;
    }
    char line[96];
    TextWriter(line).append("[scripts] ", script.name, " started");
    log(line);
    changePages();
}

/* What it has to say at the end, without any waiting. */
int callStopHandlers(lua_State *state) {
    lua_getfield(state, LUA_REGISTRYINDEX, handlersName);
    if (lua_getfield(state, -1, "stopped") != LUA_TTABLE) {
        return 0;
    }
    const int handlers = lua_gettop(state);
    const auto size = static_cast<int>(lua_rawlen(state, handlers));
    for (int i = 1; i <= size; i++) {
        lua_rawgeti(state, handlers, i);
        if (lua_pcall(state, 0, 0, 0) != LUA_OK) {
            lua_pop(state, 1);
        }
    }
    return 0;
}

void undoPlayerChanges(Script &script) {
    const Player player = Player::current();
    if (player && script.changes.isInvincible) {
        player.setInvincible(false);
    }
    if (player && script.changes.isFrozen) {
        player.setFrozen(false);
    }
    if (player && script.changes.isHidden) {
        player.setVisible(true);
    }
    script.changes = {};
}

/* --- Threads -------------------------------------------------------------------------------------- */

/* The message of an error is in the thread, which is over. */
int throwFrom(lua_State *state, lua_State *thread) {
    if (lua_type(thread, -1) == LUA_TSTRING) {
        lua_xmove(thread, state, 1);
    } else {
        lua_pushliteral(state, "unknown error");
    }
    lua_closethread(thread, state);
    return lua_error(state);
}

int resume(lua_State *state) {
    auto &thread = *static_cast<Thread *>(lua_touserdata(state, 1));
    int32_t arguments = thread.arguments;
    if (thread.isMade) {
        pushEntity(thread.state, thread.made);
        arguments = 1;
    }
    thread.isMade = false;
    thread.arguments = 0;
    thread.wakeAt = clock;
    int results = 0;
    const int status = lua_resume(thread.state, state, arguments, &results);
    if (status == LUA_YIELD) {
        lua_pop(thread.state, results);
        return 0;
    }
    thread.isDone = true;
    luaL_unref(state, LUA_REGISTRYINDEX, thread.place);
    return status == LUA_OK ? 0 : throwFrom(state, thread.state);
}

void runThread(Script &script, Thread &thread) {
    constexpr int64_t steps = 200'000;
    char error[sizeof script.problem];
    current = &thread;
    const bool isFine = runLua(script.state, resume, &thread, error, steps);
    current = nullptr;
    if (!isFine) {
        thread.isDone = true;
        script.errors++;
        report(script, error);
    }
}

/* Threads that start meanwhile run in the next frame. */
void runThreads(Script &script) {
    const int32_t before = script.threads.size();
    for (int32_t i = 0; i < before && !script.wantsStop; i++) {
        Thread &thread = script.threads[i];
        if (!thread.isDone && !thread.isWaiting && thread.wakeAt <= clock) {
            runThread(script, thread);
        }
    }
    for (int32_t i = script.threads.size() - 1; i >= 0; i--) {
        if (script.threads[i].isDone) {
            script.threads.remove(i);
        }
    }
}

/* --- Events --------------------------------------------------------------------------------------- */

struct Event {
    const char *name = "";
    PushValues push = nullptr;
    Entity entity;
    int32_t number = 0;
    int32_t before = 0;
    Weapon weapon = Weapon::None;
    Weapon weaponBefore = Weapon::None;
};

FixedList<Event, 32> events;

const Event &eventOf(const void *data) {
    return *static_cast<const Event *>(data);
}

int pushNothing(lua_State * /*state*/, const void * /*data*/) {
    return 0;
}

int pushVehicle(lua_State *state, const void *data) {
    pushEntity(state, eventOf(data).entity);
    return 1;
}

int pushStars(lua_State *state, const void *data) {
    lua_pushinteger(state, eventOf(data).number);
    lua_pushinteger(state, eventOf(data).before);
    return 2;
}

void pushWeapon(lua_State *state, Weapon weapon) {
    if (const WeaponInfo *const info = infoOf(weapon)) {
        lua_pushstring(state, info->englishName);
    } else {
        lua_pushnil(state);
    }
}

int pushWeapons(lua_State *state, const void *data) {
    pushWeapon(state, eventOf(data).weapon);
    pushWeapon(state, eventOf(data).weaponBefore);
    return 2;
}

/* Scripts hear about it in the next update. */
void add(const Event &event) {
    if (countRunning() > 0) {
        events.add(event);
    }
}

constexpr Events gameEvents = {
    .playStarted = [] { add({.name = "playStarted", .push = pushNothing}); },
    .playerDied = [] { add({.name = "playerDied", .push = pushNothing}); },
    .playerRevived = [] { add({.name = "playerRevived", .push = pushNothing}); },
    .vehicleEntered =
        [](const Vehicle &vehicle) { add({.name = "vehicleEntered", .push = pushVehicle, .entity = vehicle}); },
    .vehicleLeft = [](const Vehicle &vehicle) { add({.name = "vehicleLeft", .push = pushVehicle, .entity = vehicle}); },
    .weaponChanged =
        [](Weapon weapon, Weapon before) {
            add({.name = "weaponChanged", .push = pushWeapons, .weapon = weapon, .weaponBefore = before});
        },
    .wantedLevelChanged =
        [](int32_t stars, int32_t before) {
            add({.name = "wantedChanged", .push = pushStars, .number = stars, .before = before});
        },
    .menuOpened = [] { add({.name = "menuOpened", .push = pushNothing}); },
    .menuClosed = [] { add({.name = "menuClosed", .push = pushNothing}); },
};

struct Calling {
    const char *event;
    int place;
    PushValues push;
    const void *data;
};

/* Each handler becomes a thread, so it may wait. */
int startHandlers(lua_State *state) {
    const auto &calling = *static_cast<const Calling *>(lua_touserdata(state, 1));
    lua_getfield(state, LUA_REGISTRYINDEX, handlersName);
    if (lua_getfield(state, -1, calling.event) != LUA_TTABLE) {
        return 0;
    }
    const int handlers = lua_gettop(state);
    const auto size = static_cast<int>(lua_rawlen(state, handlers));
    for (int i = 1; i <= size; i++) {
        const int values = calling.push(state, calling.data);
        lua_rawgeti(state, handlers, i);
        startThread(state, values);
    }
    return 0;
}

int startFunction(lua_State *state) {
    const auto &calling = *static_cast<const Calling *>(lua_touserdata(state, 1));
    const int values = calling.push(state, calling.data);
    lua_rawgeti(state, LUA_REGISTRYINDEX, calling.place);
    startThread(state, values);
    return 0;
}

void call(Script &script, lua_CFunction work, Calling calling) {
    char error[sizeof script.problem];
    if (script.state && !runLua(script.state, work, &calling, error)) {
        script.errors++;
        report(script, error);
    }
}

/* --- Every frame ---------------------------------------------------------------------------------- */

void update(Script &script) {
    if (script.isOn && !script.state && !script.hasFailed && launch == Launch::Started && !ScriptFiles::isReading()) {
        start(script);
    }
    if (!script.state) {
        return;
    }
    updateRows(script);
    for (const Event &event : events) {
        callHandlers(script, event.name, event.push, &event);
    }
    runThreads(script);
    if (script.wantsStop) {
        setOn(script, false);
    } else if (script.errors >= mostErrors) {
        fail(script, "It had too many problems and was stopped");
    }
}

void updateAll() {
    constexpr float milliseconds = 1000.0F;
    clockSeconds += realTime.passed() * milliseconds;
    const auto whole = static_cast<int64_t>(clockSeconds);
    clock += whole;
    clockSeconds -= static_cast<float>(whole);

    updateLaunch();
    updateFolder();
    updateWorld();
    updateDuty();
    updatePictures();
    for (Script &script : all) {
        if (script.isThere) {
            update(script);
        }
    }
    events.clear();
    updatePages();
}

bool wasRunning[most]; /* before the last stopAll */

/* Nothing runs yet, and nobody knows which scripts there are. */
void reset() {
    for (Script &script : all) {
        stop(script);
        script.isThere = false;
        script.isOn = false;
        wasRunning[placeOf(script)] = false;
    }
    resetWorld();
    events.clear();
    clock = 0;
    isFirstUpdate = true;
    wasReading = false;
    counted = -1;
    changePages();
    updatePages();
}

} // namespace

int32_t placeOf(const Script &script) {
    return static_cast<int32_t>(&script - all);
}

Script &scriptOf(lua_State *state) {
    return **static_cast<Script **>(lua_getextraspace(state));
}

int64_t now() {
    return clock;
}

bool isRunning(const Script &script) {
    return script.isThere && script.state != nullptr;
}

void stop(Script &script) {
    if (!script.state) {
        return;
    }
    constexpr int64_t steps = 100'000;
    char error[64];
    runLua(script.state, callStopHandlers, nullptr, error, steps);
    closeLua(script.state);
    script.state = nullptr;
    script.threads.clear();
    removeRows(script);
    removePicture(script);
    endDuty(script);
    endUniform(script);
    clearWorld(script);
    undoPlayerChanges(script);
    script.wantsStop = false;
    changePages();
}

void setOn(Script &script, bool on) {
    script.isOn = on;
    script.hasFailed = false;
    script.errors = 0;
    if (on) {
        script.problem[0] = '\0';
        begin();
    } else {
        stop(script);
    }
    saveNames();
    changePages();
}

void startAgain(Script &script) {
    stop(script);
    setOn(script, true);
}

void report(Script &script, const char *problem) {
    /* The same one again and again would hide everything else that the game has to say. */
    constexpr int64_t pause = 10 * second;
    static int64_t shownAt;
    char before[sizeof script.problem];
    copyText(before, script.problem);
    copyText(script.problem, problem);
    for (char &letter : script.problem) {
        letter = letter == '~' ? '-' : letter; /* it would change colours on the screen */
    }
    char text[sizeof script.problem + sizeof script.title + 32];
    TextWriter(text).append("[scripts] ", script.name, ": ", script.problem);
    log(text);
    if (!sameText(before, script.problem) || clock < shownAt || clock - shownAt > pause) {
        shownAt = clock;
        TextWriter(text).append("~r~", script.title, "~s~: ", script.problem);
        showHelp(text);
    }
    changePages();
}

void startThread(lua_State *state, int32_t arguments, int64_t delay) {
    Script &script = scriptOf(state);
    luaL_checktype(state, -1, LUA_TFUNCTION);
    if (script.threads.isFull()) {
        luaL_error(state, "a script can have %d threads at once", int{mostThreads});
    }
    lua_State *const thread = lua_newthread(state);
    /* The function goes first, then what it gets. */
    lua_pushvalue(state, -2);
    lua_xmove(state, thread, 1);
    for (int32_t i = 0; i < arguments; i++) {
        lua_pushvalue(state, -2 - arguments + i);
        lua_xmove(state, thread, 1);
    }
    const int place = luaL_ref(state, LUA_REGISTRYINDEX);
    lua_pop(state, arguments + 1);
    script.threads.add({
        .state = thread,
        .place = place,
        .arguments = arguments,
        .wakeAt = clock + delay,
        .number = ++lastThread,
    });
}

Thread &currentThread(lua_State *state) {
    if (!current || current->state != state) {
        luaL_error(state, "this cannot wait here, only in the script itself, a thread or an event");
    }
    return *current;
}

int waitForMade(lua_State *state) {
    currentThread(state).isWaiting = true;
    return lua_yield(state, 0);
}

bool finishWaiting(Script &script, uint32_t run, uint32_t thread, const Entity &made) {
    if (!script.state || script.run != run) {
        return false;
    }
    for (Thread &one : script.threads) {
        if (one.number == thread && one.isWaiting) {
            one.isWaiting = false;
            one.isMade = true;
            one.made = made;
            one.wakeAt = clock;
            return true;
        }
    }
    return false;
}

void callHandlers(Script &script, const char *event, PushValues push, const void *data) {
    call(script, startHandlers, {.event = event, .place = 0, .push = push, .data = data});
}

void callFunction(Script &script, int place, PushValues push, const void *data) {
    call(script, startFunction, {.event = "", .place = place, .push = push, .data = data});
}

bool isAnyOn() {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Script &script : all) {
        if (script.isThere && script.isOn) {
            return true;
        }
    }
    return false;
}

void stopAll() {
    if (!isAnyOn()) {
        return; /* so that the last time can still be undone */
    }
    for (Script &script : all) {
        wasRunning[placeOf(script)] = script.isThere && script.isOn;
        if (script.isThere && script.isOn) {
            setOn(script, false);
        }
    }
}

bool undoStopAll() {
    bool any = false;
    for (Script &script : all) {
        if (script.isThere && wasRunning[placeOf(script)]) {
            setOn(script, true);
            any = true;
        }
        wasRunning[placeOf(script)] = false;
    }
    return any;
}

} // namespace scripts

const Feature scriptsFeature = {
    .settings = scripts::settings,
    .init = scripts::reset,
    .frame = scripts::updateAll,
    .events = &scripts::gameEvents,
    .render = scripts::renderPictures,
    .hudGone = scripts::forgetPictures,
};
