#include "check.hpp"
#include "fake_natives.hpp"
#include "fake_picture.hpp"
#include "fake_wardrobe.hpp"
#include "recorded.hpp"

#include "misc/misc.hpp"
#include "misc/screen_effects.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

/* How the picture looks: colours, lines, night vision and the camera of crashes. */

using namespace ol;

/* --- Colours --------------------------------------------------------------------------------- */

TEST(changesTheColours) {
    test::start("colour_red=150");
    FakeChange::use();
    test::frame();
    CHECK_EQUAL(FakeChange::shown, 1U);
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours), 1.0F);
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours + 0x8), 1.5F);
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours + 0x9), 1.0F);
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours + 0x13), -1.0F); /* left to its own slider */

    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Effects Menu"));
    CHECK(test::choose("Colours"));
    CHECK(test::select("Look"));
    test::press(buttons::padRight);
    CHECK(test::shows("Black and white"));
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours + 0x13), 0.0F);

    CHECK(test::choose("Reset colours"));
    test::frame();
    CHECK_EQUAL(FakeChange::shown, 0U);
    CHECK(FakeChange::numbers == FakeChange::own());
}

TEST(takesAwayColoursOfAnEarlierMenu) {
    test::start();
    FakeChange::use();
    FakeChange::numbers.assign(7, {.id = FakeChange::colours, .value = 1.0F, .unknown = 1.0F});
    FakeChange::numbers[1] = {.id = FakeChange::colours + 0x8, .value = 2.0F, .unknown = 0.0F};
    FakeChange::shown = 1;
    test::frame();
    CHECK_EQUAL(FakeChange::shown, 0U);
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours), 0.0F);
    CHECK_EQUAL(FakeChange::valueOf(FakeChange::colours + 0x8), -1.0F);
}

/* --- Lines ----------------------------------------------------------------------------------- */

TEST(drawsTheWorldAsLines) {
    constexpr size_t pointers = 0x10;
    constexpr size_t states = 0x36c;
    alignas(8) static uint8_t table[0x400];
    static uint8_t selected;
    const uint8_t known[][16] = {{3, 3, 1}, {3, 1, 1}, {2, 1, 1}, {2, 3, 1}};
    const void *const made = table;
    for (size_t i = 0; i < std::size(known); i++) {
        std::memcpy(table + pointers + (i * sizeof made), &made, sizeof made);
        std::memcpy(table + states + (i * sizeof known[i]), known[i], sizeof known[i]);
    }
    test::start();
    selected = 3; /* as an earlier menu left it */
    test::put(menu::addresses::rasterStates, &table);
    test::put(menu::addresses::worldRasterState, &selected);
    test::frame();
    CHECK_EQUAL(selected, 0);

    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Screen Effects"));
    CHECK(test::choose("Wireframe"));
    test::frame();
    CHECK_EQUAL(selected, 3);
    CHECK(test::choose("Wireframe"));
    test::frame();
    CHECK_EQUAL(selected, 0);
}

/* --- The camera of crashes ------------------------------------------------------------------- */

namespace {

constexpr uint32_t sceneCameras = 0xbf3144a0;

/* The table with how cameras behave, which only has those of scenes. */
struct FakeCameras {
    struct Slot {
        uint32_t key;
        const void *data;
    };
    struct Group {
        uint8_t tags[16];
        Slot slots[16];
    };

    static inline Group group;
    static inline struct {
        uint32_t groups;
        uint32_t slots;
        Group *first;
    } table;
    alignas(8) static inline uint8_t cameras[0xf0];

    static uint8_t &flagsOf(size_t index) { return cameras[0x3c + (index * 0x40)]; }

    static void use() {
        const uint32_t names[] = {0xbaee1cd8, 0x8edaeadb, 0xce4830cb};
        for (size_t i = 0; i < std::size(names); i++) {
            std::memcpy(cameras + 0x30 + (i * 0x40), &names[i], sizeof names[i]);
            flagsOf(i) = 0x10;
        }
        std::ranges::fill(group.tags, uint8_t{0x80});
        group.tags[2] = sceneCameras & 0x7fU;
        group.slots[2] = {.key = sceneCameras, .data = cameras};
        table = {.groups = 1, .slots = 1, .first = &group};
        test::put(menu::addresses::cameraData, &table);
    }
};

} // namespace

TEST(slowsTheGameDownWhileTheMenuIsOpen) {
    using TimeScale = test::Recorded<menu::natives::timeScale>;
    test::start();
    TimeScale::use();
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::select("Slow motion while menu is open"));
    test::frames(2);
    CHECK_EQUAL(TimeScale::count, 0);
    for (const float scale : {0.5F, 0.25F, 0.1F}) {
        test::press(buttons::padRight);
        test::frames(2);
        CHECK_EQUAL(TimeScale::args[0].f, scale);
    }
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::frames(2);
    CHECK_EQUAL(TimeScale::args[0].f, 1.0F);
}

TEST(leavesOutTheCameraOfCrashes) {
    constexpr int32_t enough = 40;
    test::start("no_crash_camera=1");
    FakeCameras::use();
    test::frames(enough);
    CHECK_EQUAL(FakeCameras::flagsOf(0), 0x10);
    CHECK_EQUAL(FakeCameras::flagsOf(1), 0x14);
    CHECK_EQUAL(FakeCameras::flagsOf(2), 0x10);

    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Player Camera"));
    CHECK(test::choose("No slow-motion camera in crashes"));
    test::frames(enough);
    CHECK_EQUAL(FakeCameras::flagsOf(1), 0x10);

    FakeCameras::flagsOf(1) = 0x14; /* a mission does the same */
    test::frames(enough);
    CHECK_EQUAL(FakeCameras::flagsOf(1), 0x14);
}

/* --- The list of effects ---------------------------------------------------------------------- */

namespace {

/* Whether the page has a group with this many of the missions. */
bool listsMissions(int32_t effects) {
    const std::string label = "Missions & games (" + std::to_string(effects) + ")";
    test::putRest(needs<effectNeeds>);
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Screen Effects"));
    CHECK(test::choose("All screen effects"));
    return test::choose(label.c_str());
}

int32_t missionEffects() {
    for (const CatalogGroup &group : screenEffectGroups) {
        if (sameText(group.name, "Missions & games")) {
            return group.entries.size();
        }
    }
    return 0;
}

} // namespace

TEST(leavesOutEffectsThatAreSwitchedOff) {
    test::start();
    FakeChange::use();
    CHECK(listsMissions(missionEffects() - 1));
    CHECK(!test::select("PartyMode 01"));

    test::start();
    FakeChange::use();
    FakeChange::changes[0].flags = 0x10;
    CHECK(listsMissions(missionEffects()));
    CHECK(test::select("PartyMode 01"));
}

/* --- Night vision goggles -------------------------------------------------------------------- */

namespace {

using test::FakeWardrobe;
using Ids = std::vector<uint32_t>;
using Effect = test::Recorded<menu::natives::screenEffect>;
using ClearEffect = test::Recorded<menu::natives::screenEffectClear>;

constexpr int32_t enoughToDress = 70;

enum Piece : uint32_t { Tee = 20, Shades = 30, Chinos = 40, Sneakers = 50, Goggles = 0x94cb20e2 };

struct Town {
    Town() {
        wardrobe.sell(Tee, ClothesSlot::TShirts, FakeWardrobe::men);
        wardrobe.sell(Shades, ClothesSlot::Sunglasses, FakeWardrobe::men);
        wardrobe.sell(Chinos, ClothesSlot::Trousers, FakeWardrobe::men);
        wardrobe.sell(Sneakers, ClothesSlot::Shoes, FakeWardrobe::men);
        wardrobe.add(Goggles, ClothesSlot::Goggles);
        Effect::use();
        ClearEffect::use();
        test::putRest(needs<effectNeeds>);
    }

    FakeWardrobe wardrobe;
};

} // namespace

TEST(wearsGogglesForNightVision) {
    test::start();
    Town town;
    town.wardrobe.wear({Tee, Shades, Chinos, Sneakers});
    test::openMenu();
    CHECK(test::choose("Camera & HUD Menu"));
    CHECK(test::choose("Screen Effects"));
    CHECK(test::choose("Night vision goggles"));
    test::frames(enoughToDress);
    CHECK(std::ranges::count(town.wardrobe.worn(), Goggles) == 1);
    CHECK_EQUAL(Effect::args[0].u, 0x8655eac1U);

    town.wardrobe.wear({Tee, Chinos, Sneakers, Goggles}); /* the game does not let anybody wear both */
    CHECK(test::choose("Night vision goggles"));
    test::frames(enoughToDress);
    CHECK(town.wardrobe.worn() == Ids({Tee, Shades, Chinos, Sneakers}));
    CHECK_EQUAL(ClearEffect::count, 1);
}

TEST(takesOffGogglesOfAnEarlierMenu) {
    test::start();
    Town town;
    town.wardrobe.wear({Tee, Chinos, Sneakers, Goggles});
    test::frames(enoughToDress);
    CHECK(town.wardrobe.worn() == Ids({Tee, Chinos, Sneakers}));
}
