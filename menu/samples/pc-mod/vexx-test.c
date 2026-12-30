/* A small mod for the PC version of the game, made with the functions of ViceHook. It shows whether mods for the PC work
 * on a console, and how such a mod looks. It needs nothing but this file:
 *
 *     python3 base/tools/build_pc_mod.py menu/samples/pc-mod/vexx-test.c vexx-test.asi
 *
 * F7 brings a car, F8 a dog, and F9 shows or hides its text. It also has a page of its own in the menu.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#define IMPORT(library, result, name, arguments) __declspec(dllimport) result name arguments

typedef struct {
    float x, y, z, unused;
} Vector3;

typedef struct {
    uint64_t a, b;
} Entity;

typedef struct {
    uint32_t size;
    int kind;
    const char *label;
    const char *options;
    int value, min, max, step;
    int link;
    void (*callback)(int page, int item, int value, void *data);
    void *data;
} MenuItem;

enum { itemAction, itemToggle, itemChoice, itemSlider, itemLink, itemInfo };

IMPORT(ViceHook, void, scriptRegister, (void *module, void (*main)(void)));
IMPORT(ViceHook, void, scriptWait, (uint32_t milliseconds));
IMPORT(ViceHook, void, keyboardHandlerRegister, (void (*handler)(uint32_t key, uint16_t repeats, uint8_t place,
                                                                 int isAdditional, int hasAlt, int wasDown, int isUp)));
IMPORT(ViceHook, void, unloadHandlerRegister, (void *module, void (*handler)(void)));
IMPORT(ViceHook, void, nativeInit, (uint64_t id));
IMPORT(ViceHook, void, nativePush64, (uint64_t value));
IMPORT(ViceHook, uint64_t *, nativeCall, (void));
IMPORT(ViceHook, int, nativeExists, (uint64_t id));
IMPORT(ViceHook, int, spawnVehicle, (uint64_t model, Vector3 place, float heading, Entity *out));
IMPORT(ViceHook, int, spawnPed, (uint64_t model, Vector3 place, float heading, Entity *out));
IMPORT(ViceHook, int, worldGetNear, (int kind, const Vector3 *place, float radius, Entity *out, int room));
IMPORT(ViceHook, int, giveWeapon, (Entity person, uint32_t weapon));
IMPORT(ViceHook, void, drawRect, (float x, float y, float width, float height, uint32_t color));
IMPORT(ViceHook, void, drawText, (const char *text, float x, float y, float size, uint32_t color, int align));
IMPORT(ViceHook, float, getTextWidth, (const char *text, float size));
IMPORT(ViceHook, void, showNotification, (const char *text));
IMPORT(ViceHook, uint32_t, hudSubtitle, (const char *text, int milliseconds));
IMPORT(ViceHook, void, logLine, (const char *text));
IMPORT(ViceHook, int, menuPageAdd, (void *module, const char *title));
IMPORT(ViceHook, int, menuItemAdd, (int page, const MenuItem *item));
IMPORT(ViceHook, int, menuItemSet, (int page, int item, int value));
IMPORT(ViceHook, int, configGetInt, (const char *section, const char *key, int otherwise));
IMPORT(ViceHook, int, configSet, (const char *section, const char *key, const char *value));
IMPORT(KERNEL32, uint64_t, GetTickCount64, (void));
IMPORT(ucrtbase, int, __stdio_common_vsprintf, (uint64_t options, char *out, size_t size, const char *format,
                                                void *language, va_list arguments));

int _fltused = 1;

static const uint64_t playerPed = 0x6471F11FF69D8A77;        /* PLAYER::PLAYER_PED_ID */
static const uint64_t offsetFromEntity = 0x4F1ED7B7E7660CD7; /* ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS */
static const uint64_t headingOfEntity = 0x91D0AAF83DCF226A;  /* ENTITY::GET_ENTITY_HEADING */
static const uint64_t banshee = 0x4892BE1F9E76DE37;
static const uint64_t dog = 0x1CFE14F55D98CE23;
static const uint32_t arcadePistol = 0x7F0243FE;

static int page, showRow;
static volatile int wantsCar, wantsDog, isShown = 1, textSize = 30, color;

static void print(char *out, size_t size, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    __stdio_common_vsprintf(2, out, size, format, 0, arguments);
    va_end(arguments);
}

/* --- The game ------------------------------------------------------------------------------------------ */

typedef union {
    Vector3 vector;
    Entity entity;
    uint64_t cells[2];
    float number;
} Value;

static Value call(uint64_t id, const Value *arguments, int count) {
    nativeInit(id);
    for (int i = 0; i < count; i++) {
        nativePush64(arguments[i].cells[0]);
        nativePush64(arguments[i].cells[1]);
    }
    const uint64_t *const answer = nativeCall();
    const Value value = {.cells = {answer[0], answer[1]}};
    return value;
}

static Value player(void) {
    return call(playerPed, 0, 0);
}

static Vector3 inFrontOfPlayer(float distance) {
    const Value arguments[2] = {player(), {.vector = {0, distance, 0, 0}}};
    return call(offsetFromEntity, arguments, 2).vector;
}

static float heading(void) {
    const Value me = player();
    return call(headingOfEntity, &me, 1).number;
}

static void bringCar(void) {
    Entity car;
    if (spawnVehicle(banshee, inFrontOfPlayer(6), heading(), &car)) {
        showNotification("The test mod made a Banshee");
    } else {
        showNotification("The test mod could not make a car");
    }
}

static void bringDog(void) {
    Entity made;
    if (spawnPed(dog, inFrontOfPlayer(3), heading(), &made)) {
        showNotification("The test mod made a dog");
    } else {
        showNotification("The test mod could not make a dog");
    }
}

/* --- The page ---------------------------------------------------------------------------------------------- */

static void onCar(int ownPage, int item, int value, void *data) {
    (void)ownPage, (void)item, (void)value, (void)data;
    wantsCar = 1;
}

static void onDog(int ownPage, int item, int value, void *data) {
    (void)ownPage, (void)item, (void)value, (void)data;
    wantsDog = 1;
}

static void onPistol(int ownPage, int item, int value, void *data) {
    (void)ownPage, (void)item, (void)value, (void)data;
    showNotification(giveWeapon(player().entity, arcadePistol) ? "Here is a pistol" : "No pistol this time");
}

static void onCount(int ownPage, int item, int value, void *data) {
    (void)ownPage, (void)item, (void)value, (void)data;
    char text[80];
    const Vector3 place = inFrontOfPlayer(0);
    print(text, sizeof text, "%d people and %d vehicles within 50 metres", worldGetNear(0, &place, 50, 0, 0),
          worldGetNear(1, &place, 50, 0, 0));
    showNotification(text);
}

static void onSetting(int ownPage, int item, int value, void *data) {
    (void)ownPage, (void)item;
    char text[16];
    *(volatile int *)data = value;
    print(text, sizeof text, "%d", value);
    configSet("Text", data == &isShown ? "shown" : data == &color ? "color" : "size", text);
}

static void addPage(void *module) {
    const int more = menuPageAdd(module, "About This Mod");
    page = menuPageAdd(module, "Vexx Test Mod");
#define ROW(...) menuItemAdd(page, &(const MenuItem){.size = sizeof(MenuItem), __VA_ARGS__})
    ROW(.kind = itemAction, .label = "Give me a car (F7)", .callback = onCar);
    ROW(.kind = itemAction, .label = "Give me a dog (F8)", .callback = onDog);
    ROW(.kind = itemAction, .label = "Give me a pistol", .callback = onPistol);
    ROW(.kind = itemAction, .label = "Count who is near", .callback = onCount);
    showRow = ROW(.kind = itemToggle, .label = "Show the text (F9)", .value = isShown, .callback = onSetting,
                  .data = (void *)&isShown);
    ROW(.kind = itemChoice, .label = "Color", .options = "White\nPink\nGreen", .value = color, .callback = onSetting,
        .data = (void *)&color);
    ROW(.kind = itemSlider, .label = "Size", .value = textSize, .min = 20, .max = 60, .step = 5, .callback = onSetting,
        .data = (void *)&textSize);
    ROW(.kind = itemLink, .label = "About", .link = more);
    menuItemAdd(more, &(const MenuItem){.size = sizeof(MenuItem), .kind = itemInfo, .label = "A test from XyraLScripts"});
}

/* --- Its script ------------------------------------------------------------------------------------------------ */

static void onKey(uint32_t key, uint16_t repeats, uint8_t place, int isAdditional, int hasAlt, int wasDown, int isUp) {
    (void)repeats, (void)place, (void)isAdditional, (void)hasAlt;
    if (isUp || wasDown) {
        return;
    }
    wantsCar |= key == 0x76;
    wantsDog |= key == 0x77;
    if (key == 0x78) {
        isShown = !isShown;
        menuItemSet(page, showRow, isShown);
    }
}

static void draw(int seconds) {
    static const uint32_t colors[] = {0xFFFFFFFF, 0xFF5FB0FF, 0x6BE38CFF};
    char text[96];
    const Vector3 place = inFrontOfPlayer(0);
    const float size = (float)textSize / 1000;
    print(text, sizeof text, "PC mod works: %d s, you are at %.1f, %.1f, %.1f", seconds, place.x, place.y, place.z);
    drawRect(0.02f, 0.05f, getTextWidth(text, size) + 0.02f, size * 2, 0x000000A0);
    drawText(text, 0.03f, 0.05f + size * 0.4f, size, colors[color % 3], 0);
}

static void scriptMain(void) {
    logLine("The test mod has started");
    if (!nativeExists(playerPed)) {
        logLine("The game's functions are not there");
        return;
    }
    hudSubtitle("The test mod is on: F7 for a car", 5000);
    const uint64_t start = GetTickCount64();
    for (;;) {
        if (wantsCar) {
            wantsCar = 0;
            bringCar();
        }
        if (wantsDog) {
            wantsDog = 0;
            bringDog();
        }
        if (isShown) {
            draw((int)((GetTickCount64() - start) / 1000));
        }
        scriptWait(0);
    }
}

static void onEnd(void) {
    logLine("The test mod has ended");
}

int DllMain(void *module, uint32_t reason, void *reserved) {
    (void)reserved;
    if (reason == 1) {
        isShown = configGetInt("Text", "shown", 1);
        color = configGetInt("Text", "color", 0);
        textSize = configGetInt("Text", "size", 30);
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
        unloadHandlerRegister(module, onEnd);
        addPage(module);
    }
    return 1;
}
