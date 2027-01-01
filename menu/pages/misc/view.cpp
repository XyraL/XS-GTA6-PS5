#include "common/fixed_list.hpp"
#include "common/picture_change.hpp"
#include "misc/bodycam.hpp"
#include "misc/film_look.hpp"
#include "misc/misc.hpp"
#include "misc/night_goggles.hpp"
#include "misc/screen_effects.hpp"
#include "misc/wireframe.hpp"

using namespace ol;

namespace {

/* --- Camera shake ---------------------------------------------------------------------------- */

constexpr uint32_t shakes[] = {0, 0xec6aa82d, 0x38208c89};

} // namespace

namespace cameraShake {

int32_t kind;
int32_t amount;
const char *const names[] = {"Off", "Hand", "Drunk", nullptr};
static_assert(count(names) == count(shakes) + 1, "one name for each shake");

void stop() {
    menu::natives::cameraStopShake.call(1);
}

} // namespace cameraShake

namespace {

/* The game ends it by itself after a while. */
void keepShaking(uint32_t kind, float amount) {
    if (!menu::natives::cameraShaking.call<bool>()) {
        menu::natives::cameraShake.call(kind, amount);
    }
}

/* The one that the player chose, or else that of the bodycam. */
void updateShake() {
    constexpr uint32_t shakeFrames = 10;
    constexpr uint32_t hand = shakes[1];
    static float ofBodycam;
    const float wanted = cameraShake::kind == 0 ? bodycam::shake() : 0.0F;
    if (wanted != ofBodycam) {
        if (ofBodycam > 0.0F) {
            cameraShake::stop();
        }
        ofBodycam = wanted;
    }
    if (!isTick(shakeFrames)) {
        return;
    }
    if (cameraShake::kind != 0) {
        keepShaking(shakes[cameraShake::kind], static_cast<float>(cameraShake::amount) / 10.0F);
    } else if (wanted > 0.0F) {
        keepShaking(hand, wanted);
    }
}

/* --- Screen effects -------------------------------------------------------------------------- */

constexpr uint32_t noEffect = 0;

bool nightVision;
bool drunk;
uint32_t chosenEffect;  /* from the list, or none */
int32_t effectStrength; /* percent */

void showEffect(uint32_t effect, int32_t strength) {
    if (effect == noEffect) {
        menu::natives::screenEffectClear.call();
        return;
    }
    menu::natives::screenEffect.call(effect);
    menu::natives::screenEffectStrength.call(static_cast<float>(strength) / 100.0F);
}

/* The game shows one at a time. */
uint32_t wantedEffect(const Player &player) {
    constexpr uint32_t nightVisionEffect = 0x8655eac1;
    constexpr uint32_t drunkEffect = 0x926b7772;
    const bool isAiming = aimNightVision && padInput().isHeld(buttons::l2) && !player.vehicle();
    if (nightVision || nightGoggles || isAiming) {
        return nightVisionEffect;
    }
    return drunk ? drunkEffect : chosenEffect;
}

void updateEffect(const Player &player) {
    static uint32_t shown;
    static int32_t shownStrength;
    uint32_t effect = wantedEffect(player);
    int32_t strength = effectStrength;
    if (effect == noEffect) {
        effect = bodycam::lens();
        strength = bodycam::lensStrength();
    }
    if (effect == noEffect && picture::shownStrength() > 0) {
        effect = picture::look.filter;
        strength = mixed(picture::look.filterStrength, lookRanges::fromZero, picture::shownStrength());
    }
    if (effect != shown || (effect != noEffect && strength != shownStrength)) {
        showEffect(effect, strength);
        shown = effect;
        shownStrength = strength;
    }
}

EntitySwitch drunkWalk(drunk, [](const Entity &player, bool on) {
    menu::natives::pedDrunk.call(player, on, on ? 1.0F : 0.0F);
});

void frame() {
    const Player player = Player::current();
    drunkWalk.update(player);
    updateEffect(player);
    updateShake();
}

/* --- The pages ------------------------------------------------------------------------------- */

/* The game skips some of its changes. */
bool isSwitchedOff(const CatalogEntry &effect) {
    constexpr uintptr_t flagsField = 0x48;
    constexpr uint32_t off = 0x40;
    const PictureChange *const change = findPictureChange(static_cast<uint32_t>(effect.id));
    return change && (memory::read<uint32_t>(reinterpret_cast<uintptr_t>(change) + flagsField) & off) != 0;
}

int32_t countWorking(const CatalogGroup &group) {
    int32_t working = 0;
    for (const CatalogEntry &effect : group.entries) {
        working += isSwitchedOff(effect) ? 0 : 1;
    }
    return working;
}

/* All groups, without the effects that can do nothing as long as there is room to leave them out. */
List<const CatalogGroup> workingEffects() {
    constexpr int32_t room = 256;
    static FixedList<CatalogEntry, room> effects;
    static FixedList<CatalogGroup, Catalog::mostGroups> groups;
    effects.clear();
    groups.clear();
    for (const CatalogGroup &group : screenEffectGroups) {
        const int32_t working = countWorking(group);
        if (working == group.entries.size() || effects.size() + working > room) {
            groups.add(group);
            continue;
        }
        const CatalogEntry *const first = effects.end();
        for (const CatalogEntry &effect : group.entries) {
            if (!isSwitchedOff(effect)) {
                effects.add(effect);
            }
        }
        groups.add({.name = group.name, .icon = group.icon, .entries = {first, working}});
    }
    return groups;
}

extern Page allEffectsPage;

void openEffects(const Page & /*page*/) {
    static Catalog effects;
    effects = {
        .groups = workingEffects(),
        .choose = [](const CatalogEntry &entry) { chosenEffect = static_cast<uint32_t>(entry.id); },
        .needs = needs<effectNeeds>,
    };
    effects.open(allEffectsPage);
}

Page allEffectsPage = {.title = "All screen effects", .opened = openEffects, .keepsRows = true};

constexpr IntRange strengthRange = {.min = 10, .max = 100, .step = 10, .initial = 100};

constexpr Setting settings[] = {
    {"shake_amount", cameraShake::amount, cameraShake::amountRange},
    {"screen_effect_strength", effectStrength, strengthRange},
};

constexpr Item effectItems[] = {
    Toggle("Night vision", nightVision).needs(needs<effectNeeds>),
    Toggle("Night vision goggles", nightGoggles)
        .needs(needs<effectNeeds, Clothes::needs>)
        .about("Your character wears them too, and gets the hat or glasses back later"),
    Toggle("Wireframe", wireframe).needs(wireframeNeeds).about("Draws the world with lines only"),
    Toggle("Drunk mode", drunk)
        .needs(needs<effectNeeds, menu::natives::pedDrunk>)
        .about("You walk as if you were drunk, and the picture shows it"),
    Section("All screen effects"),
    Submenu("All screen effects", allEffectsPage).about("Every effect of the game; only one at a time"),
    Number("Strength", effectStrength, strengthRange, "%")
        .about("How strong the screen effect is, also for night vision"),
    Action("Stop screen effect",
           [] {
               stopScreenEffect();
               picture::look.filter = noEffect;
           }),
};

} // namespace

bool aimNightVision;

uint32_t chosenScreenEffect() {
    return chosenEffect;
}

int32_t screenEffectStrength() {
    return effectStrength;
}

void stopScreenEffect() {
    chosenEffect = noEffect;
}

const Feature viewFeature = {.settings = settings, .frame = frame};

const Page effectsPage = {.title = "Screen Effects", .items = effectItems};
