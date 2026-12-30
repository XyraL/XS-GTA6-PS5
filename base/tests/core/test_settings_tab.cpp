#include "check.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "core/settings_tab.hpp"
#include "core/settings_tab_abi.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <memory>
#include <string>
#include <vector>

/* Where the code of this program is. The linker knows. */
extern "C" const char __executable_start; // NOLINT(bugprone-reserved-identifier)
extern "C" const char etext;

/* A pretend settings menu of the game, which makes its rows as the real one does. */

using namespace ol;
using namespace ol::settingsAbi;

namespace {

using State = CodeHookBox::State;
using Routine = CodeHook::Next(Registers &registers);

constexpr uint32_t audioPage = 0xB86613FF;
constexpr uint32_t ourPage = 0x56580010;

/* The numbers of the attributes. */
uint32_t attributeNumbers[16] = {101, 0, 0, 102, 103, 0, 0, 0, 0, 0, 0, 0, 104, 105, 0, 106};
uint32_t rangeNumbers[16] = {201, 0, 0, 0, 202, 0, 0, 0, 203};

/* An attribute object of the game. */
struct GameAttributes {
    const void *functions;
    bool hasRange;
};

const uint32_t *findOfGame(const GameAttributes *attributes, uint32_t id) {
    static const uint32_t page[2] = {audioPage, 0};
    static const uint32_t least = 10;
    static const uint32_t most = 20;
    static const uint32_t step = 1;
    switch (id) {
    case 101:
    case 103:
    case 104:
        return page;
    case 201:
        return attributes->hasRange ? &least : nullptr;
    case 202:
        return attributes->hasRange ? &most : nullptr;
    case 203:
        return attributes->hasRange ? &step : nullptr;
    default:
        return nullptr;
    }
}

void *const gameFunctions[2] = {nullptr, reinterpret_cast<void *>(findOfGame)};

struct Visitor {
    uint8_t unknown[visitorPage];
    uint32_t page;
};

struct ShownRow {
    std::string title;
    std::string about;
    std::string section;
    uint32_t order;
    std::vector<std::string> names;
    uint32_t *value;
};

struct FakeSettings;
FakeSettings *fake;

uint64_t visitOfGame(Visitor *visitor, const Member *member, uint64_t third, uint64_t fourth, uint64_t fifth,
                     uint64_t sixth);
Tab *allocateTab(uint64_t size);
void beginTab(Tab *tab);
void addTab(void *list, Tab *tab);
uint32_t countTabsOf(void *list);

struct FakeSettings {
    int textKind = 0;
    GameAttributes hdrAttributes = {.functions = static_cast<const void *>(gameFunctions), .hasRange = false};
    GameAttributes brightnessAttributes = {.functions = static_cast<const void *>(gameFunctions), .hasRange = true};
    Details hdrDetails = {
        .attributes = reinterpret_cast<uintptr_t>(&hdrAttributes), .name = hdrName, .type = ValueType::Toggle};
    Details brightnessDetails = {.attributes = reinterpret_cast<uintptr_t>(&brightnessAttributes),
                                 .name = hdrBrightnessName,
                                 .type = ValueType::Number};
    GameSetting hdr = {.kind = 7, .details = reinterpret_cast<uintptr_t>(&hdrDetails)};
    GameSetting brightness = {.kind = 7, .details = reinterpret_cast<uintptr_t>(&brightnessDetails)};
    Member members[2] = {{.setting = reinterpret_cast<uintptr_t>(&hdr)},
                         {.setting = reinterpret_cast<uintptr_t>(&brightness)}};

    void *listFunctions[17] = {};
    void *list = static_cast<void *>(listFunctions);
    std::vector<std::unique_ptr<Tab>> tabs;
    uint32_t selected = 1;
    std::vector<ShownRow> rows;

    uint8_t code[4][32] = {}; /* four places to hook */

    FakeSettings() {
        fake = this;
        listFunctions[countTabs / sizeof(void *)] = reinterpret_cast<void *>(countTabsOf);
        test::put(addresses::textPlain, &textKind);
        test::remove(addresses::textForms);
        test::put(addresses::settingAttributes, &attributeNumbers);
        test::put(addresses::settingRanges, &rangeNumbers);
        test::game.host.imageBase = reinterpret_cast<uintptr_t>(&__executable_start);
        test::put(addresses::codeEnd, &etext);
        test::game.host.settingsPlaces = {
            .findText = place(0),
            .fillPage = place(1),
            .visitMember = reinterpret_cast<uintptr_t>(visitOfGame),
            .allocate = reinterpret_cast<uintptr_t>(allocateTab),
            .beginTab = reinterpret_cast<uintptr_t>(beginTab),
            .addTab = reinterpret_cast<uintptr_t>(addTab),
            .tabs = place(3),
            .selectedPlace = -0x58,
            .tabKind = 0x1111,
            .tabInnerKind = 0x2222,
            .pane = 0xE4DF46D5,
            .missing = SettingsPlaces::Missing::Nothing,
        };
    }

    ~FakeSettings() {
        test::game.host.settingsPlaces = {};
        test::game.host.imageBase = 0;
        test::remove(addresses::codeEnd);
        fake = nullptr;
    }

    FakeSettings(const FakeSettings &) = delete;
    FakeSettings &operator=(const FakeSettings &) = delete;

    [[nodiscard]] uintptr_t place(size_t i) const { return reinterpret_cast<uintptr_t>(&code[i]); }

    /* What the loader does with the requests. */
    static void installAsked() {
        for (CodeHookBox::Request &request : test::game.host.shared->codeHooks.requests) {
            if (request.state == State::Asked) {
                request.state = State::Installed;
            }
        }
    }

    static CodeHook::Next run(uintptr_t place, Registers &registers) {
        for (const CodeHookBox::Request &request : test::game.host.shared->codeHooks.requests) {
            if (request.state == State::Installed && request.place == place) {
                return reinterpret_cast<Routine *>(request.routine)(registers);
            }
        }
        return CodeHook::Next::GoOn;
    }

    /* The player opens the settings. */
    void open() {
        tabs.clear();
        uint32_t *const pointer = &selected;
        uint8_t frame[0x60] = {};
        std::memcpy(frame, &pointer, sizeof pointer);
        Registers registers = {};
        registers.r13 = reinterpret_cast<uintptr_t>(&list);
        registers.rbp = reinterpret_cast<uintptr_t>(frame) + 0x58;
        run(place(3), registers);
    }

    /* The player goes to a tab, and the game makes its rows. */
    void show(uint32_t page) {
        rows.clear();
        Registers registers = {};
        registers.rsi = page;
        run(place(1), registers);
        Visitor visitor = {.unknown = {}, .page = page};
        for (const Member &member : members) {
            visitOfGame(&visitor, &member, 3, 4, 5, 6);
        }
    }

    [[nodiscard]] std::string text(uint32_t number) const {
        Registers registers = {};
        registers.rsi = number;
        if (run(place(0), registers) != CodeHook::Next::Return) {
            return "?";
        }
        const auto *const found = reinterpret_cast<const Text *>(registers.rax);
        CHECK_EQUAL(found->kind, reinterpret_cast<uintptr_t>(&textKind));
        return found->characters;
    }

    ShownRow *row(const std::string &title) {
        for (ShownRow &each : rows) {
            if (each.title == title) {
                return &each;
            }
        }
        return nullptr;
    }
};

uint64_t visitOfGame(Visitor *visitor, const Member *member, uint64_t third, uint64_t fourth, uint64_t fifth,
                     uint64_t sixth) {
    Registers registers = {};
    registers.rdi = reinterpret_cast<uintptr_t>(visitor);
    registers.rsi = reinterpret_cast<uintptr_t>(member);
    registers.rdx = third;
    registers.rcx = fourth;
    registers.r8 = fifth;
    registers.r9 = sixth;
    CHECK(FakeSettings::run(reinterpret_cast<uintptr_t>(visitOfGame), registers) == CodeHook::Next::GoOn);
    CHECK_EQUAL(sixth, 6U);

    using Find = const uint32_t *(const void *, uint32_t);
    const auto *const setting = reinterpret_cast<const GameSetting *>(member->setting);
    const auto *const details = reinterpret_cast<const Details *>(setting->details);
    const auto *const attributes = reinterpret_cast<void *const *const *>(details->attributes);
    auto *const find = reinterpret_cast<Find *>((*attributes)[1]);
    const auto get = [&](uint32_t id) { return find(attributes, id); };
    CHECK_EQUAL(setting->kind, 7U);
    if (*get(103) != visitor->page || visitor->page != ourPage) {
        return 1;
    }
    ShownRow row = {.title = fake->text(*get(104)),
                    .about = fake->text(*get(105)),
                    .section = fake->text(*get(102)),
                    .order = get(102)[1],
                    .names = {},
                    .value = reinterpret_cast<uint32_t *>(member->value)};
    CHECK(get(106) != nullptr);
    CHECK(get(999) == nullptr);
    if (details->type == ValueType::Number) {
        CHECK_EQUAL(*get(203), 1U);
        for (uint32_t name = *get(201); name <= *get(202); name++) {
            row.names.push_back(fake->text(name));
        }
    } else {
        CHECK(get(201) == nullptr);
    }
    fake->rows.push_back(row);
    return 1;
}

Tab *allocateTab(uint64_t size) {
    CHECK_EQUAL(size, sizeof(Tab));
    auto *const tab = new Tab;
    std::memset(static_cast<void *>(tab), 0xcc, sizeof *tab);
    return tab;
}

void beginTab(Tab *tab) {
    tab->kind = 5;
    tab->innerKind = 6;
}

void addTab(void *list, Tab *tab) {
    CHECK(list == &fake->list);
    fake->tabs.emplace_back(tab);
}

uint32_t countTabsOf(void *list) {
    CHECK(list == &fake->list);
    return static_cast<uint32_t>(fake->tabs.size()) + 1;
}

/* Until the hooks are there, which takes some frames. */
void installTab() {
    for (int32_t i = 0; i < 3; i++) {
        test::frame();
        FakeSettings::installAsked();
    }
    test::frame();
}

std::string report() {
    char text[64];
    TextWriter out(text);
    writeSettingsTab(out);
    return out.text();
}

} // namespace

TEST(addsATabToTheSettingsOfTheGame) {
    test::start();
    CHECK_EQUAL(report(), "the game hides its code");
    FakeSettings settings;
    CHECK(settingsTabState() == SettingsTabState::Off);
    CHECK_EQUAL(report(), "waiting");
    installTab();
    CHECK(settingsTabState() == SettingsTabState::Ready);
    CHECK_EQUAL(report(), "ready, open the settings");
    settings.open();
    CHECK_EQUAL(report(), "shown 1x, opened 0x, rows 0");
    CHECK_EQUAL(settings.tabs.size(), 1U);
    const Tab &tab = *settings.tabs.front();
    CHECK_EQUAL(tab.kind, 0x1111U);
    CHECK_EQUAL(tab.innerKind, 0x2222U);
    CHECK_EQUAL(tab.zero, 0U);
    CHECK_EQUAL(tab.page, ourPage);
    CHECK_EQUAL(tab.pane, 0xE4DF46D5U);
    CHECK(tab.isSelected);
    CHECK_EQUAL(settings.text(tab.title), "My Tab");
    CHECK_EQUAL(settings.text(1234), "?");
    settings.selected = 0;
    settings.open();
    CHECK(!settings.tabs.front()->isSelected);
}

TEST(showsTheRowsOnlyOnTheirOwnPage) {
    test::start("speed=4\nflag=0\ncolor=2\n");
    FakeSettings settings;
    installTab();
    settings.show(audioPage);
    CHECK(settings.rows.empty());
    settings.show(ourPage);
    CHECK_EQUAL(settings.rows.size(), 2U);
    const ShownRow *const flag = settings.row("Flag");
    const ShownRow *const color = settings.row("Accent");
    CHECK(flag && color);
    CHECK_EQUAL(flag->about, "Something to try");
    CHECK_EQUAL(flag->section, "First part");
    CHECK_EQUAL(color->section, "Second part");
    CHECK_EQUAL(color->about, "");
    CHECK(flag->order > color->order);
    CHECK_EQUAL(*flag->value, 0U);
    CHECK_EQUAL(color->names.size(), 3U);
    CHECK_EQUAL(color->names[2], "Blue");
    CHECK_EQUAL(settings.text(*color->value), "Blue");
    settings.show(audioPage);
    CHECK(settings.rows.empty());
}

TEST(takesOverWhatThePlayerChangedThere) {
    test::start("flag=0\ncolor=2\n");
    FakeSettings settings;
    installTab();
    settings.show(ourPage);
    *settings.row("Flag")->value = 1;
    *settings.row("Accent")->value -= 2;
    CHECK(!test::flag);
    test::frame();
    CHECK(test::flag);
    CHECK_EQUAL(test::color, 0);
}

TEST(showsThereWhatChangedInTheMenu) {
    test::start("flag=0\ncolor=2\n");
    FakeSettings settings;
    installTab();
    test::flag = true;
    test::color = 1;
    test::frame();
    settings.show(ourPage);
    CHECK_EQUAL(*settings.row("Flag")->value, 1U);
    CHECK_EQUAL(settings.text(*settings.row("Accent")->value), "Green");
}

TEST(addsNoTabWhenItIsNotWantedOrNotPossible) {
    test::start();
    CHECK(settingsTabState() == SettingsTabState::Impossible);
    test::frame();
    CHECK(test::game.host.shared->codeHooks.requests[0].state == State::Free);

    test::wantsTab = false;
    FakeSettings settings;
    installTab();
    CHECK(settingsTabState() == SettingsTabState::Off);
    CHECK(test::game.host.shared->codeHooks.requests[0].state == State::Free);

    test::wantsTab = true;
    installTab();
    settings.open();
    CHECK_EQUAL(settings.tabs.size(), 1U);
    test::wantsTab = false;
    test::frame();
    settings.open();
    CHECK(settings.tabs.empty());
    test::wantsTab = true;
}

TEST(leavesTheTabOutWhenAHookIsRefused) {
    test::start();
    FakeSettings settings;
    test::frame();
    test::game.host.shared->codeHooks.requests[1].state = State::Refused;
    installTab();
    CHECK(settingsTabState() == SettingsTabState::Off);
    CHECK_EQUAL(report(), "refused by the game");
    settings.open();
    CHECK(settings.tabs.empty());
}

/* Where the ranges are differs a little between the versions. */
TEST(findsTheRangesNearby) {
    test::start();
    FakeSettings settings;
    uint32_t numbers[32] = {};
    std::memcpy(numbers, rangeNumbers, sizeof rangeNumbers);
    test::put(addresses::settingRanges, &numbers[15]);
    installTab();
    settings.show(ourPage);
    CHECK_EQUAL(settings.rows.size(), 2U);
}

TEST(leavesTheListsOutWithoutTheirRanges) {
    test::start();
    FakeSettings settings;
    uint32_t numbers[32] = {};
    test::put(addresses::settingRanges, &numbers[16]);
    installTab();
    settings.show(ourPage);
    CHECK_EQUAL(settings.rows.size(), 1U);
    CHECK(settings.row("Flag") != nullptr);
}
