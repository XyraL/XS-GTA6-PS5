#include "core/settings_tab.hpp"

#include "core/atomic.hpp"
#include "core/host.hpp"
#include "core/settings_tab_abi.hpp"
#include "ol/code_hook.hpp"
#include "ol/feature.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/text.hpp"

/*
 * The game asks for its settings one after the other to make the rows of a page. Four hooks give it more of them:
 *
 *     findText      gets a number for each text, and here it also finds those of the menu
 *     visitMember   looks at one setting; for the page of the menu, it is called again for each of its rows
 *     fillPage      tells which page is wanted
 *     tabs          adds the tab
 *
 * The first three change nothing on the pages of the game, and the tab only comes once all of them are in place. A row
 * is a copy of a setting that the game has, with a value and attributes of ours.
 */

namespace ol {

namespace {

using namespace settingsAbi;

/* Numbers that the game has for nothing. */
constexpr uint32_t tabPage = 0x56580010;
constexpr uint32_t tabId = 0x56580020;
constexpr uint32_t ownNames = 0x56580030; /* a list of names that the game does not know, so it asks for each text */
constexpr uint32_t firstText = 0x56580100;

/* Also what the game calls, as the second function of an object. */
struct Attributes {
    const void *functions;
    uint32_t page[2];
    uint32_t title[2];
    uint32_t about[2];
    uint32_t section[2]; /* its text, and a number that is higher for the sections further up */
    uint32_t control[2];
    uint32_t least;
    uint32_t most;
    uint32_t step;
};

/* The game keeps pointers into a row, so they stay where they are. */
struct Row {
    const Item *item = nullptr;
    Attributes attributes = {};
    GameSetting setting = {};
    Details details = {};
    uint32_t firstName = 0; /* the text of its first name */
    uint32_t shown = 0;     /* the value that the menu last put there or took from there */
    Atomic<uint32_t> value;
};

/* A setting of the game to make rows from. */
struct Model {
    GameSetting setting;
    Details details;
};

constexpr int32_t mostTexts = 192;
constexpr int32_t controlToggle = 0;
constexpr int32_t controlNames = 2;

Text texts[mostTexts];
Atomic<uint32_t> textCount;
Row rows[SettingsTab::mostRows];
int32_t rowCount;
uint32_t titleText;
bool isMade;

Model toggleModel;
Model namesModel;
Atomic<bool> hasToggleModel;
Atomic<bool> hasNamesModel;
AttributeIds ids;
Atomic<bool> hasIds;
Atomic<bool> hasRanges;
Atomic<bool> isPageWanted;
Atomic<bool> isTabWanted;

/* For the log, which only the thread of the scripts may write. */
struct Counts {
    Atomic<uint32_t> tabs;  /* how often the game added the tab */
    Atomic<uint32_t> pages; /* and made its page */
    Atomic<uint32_t> rows;  /* on the last one */
};
Counts counts;
uint32_t toldTabs;
uint32_t toldPages;

template <typename... Parts> void tell(const Parts &...parts) {
    char line[SharedBlock::logLineSize];
    log(TextWriter(line).append("tab: ", parts...).text());
}

/* --- Texts ----------------------------------------------------------------------------------- */

/* Returns its number, or 0 when there is no room. */
uint32_t addText(const char *characters) {
    const uint32_t place = textCount.load();
    if (place >= mostTexts) {
        return 0;
    }
    texts[place] = {.kind = addresses::textPlain.get(), .characters = characters};
    textCount.store(place + 1);
    return firstText + place;
}

CodeHook::Next findText(Registers &registers) {
    const uint32_t place = static_cast<uint32_t>(registers.rsi) - firstText;
    if (place >= textCount.load()) {
        return CodeHook::Next::GoOn;
    }
    registers.rax = reinterpret_cast<uintptr_t>(&texts[place]);
    return CodeHook::Next::Return;
}

/* --- Attributes ------------------------------------------------------------------------------ */

const uint32_t *findAttribute(const Attributes *attributes, uint32_t id) {
    if (id == 0) {
        return nullptr;
    }
    if (id == ids.page) {
        return attributes->page;
    }
    if (id == ids.title) {
        return attributes->title;
    }
    if (id == ids.about) {
        return attributes->about;
    }
    if (id == ids.section) {
        return attributes->section;
    }
    if (id == ids.control) {
        return attributes->control;
    }
    if (id == ids.noDefault) {
        return attributes->page;
    }
    if (attributes->control[0] != controlNames) {
        return nullptr;
    }
    if (id == ids.least) {
        return &attributes->least;
    }
    if (id == ids.most) {
        return &attributes->most;
    }
    return id == ids.step ? &attributes->step : nullptr;
}

/* As many as the game's own settings of these types have. */
uint64_t countAttributes(const Attributes *attributes) {
    return attributes->control[0] == controlNames ? 11 : 9;
}

/* 0 as a whole number and as a fraction, whichever the game expects. */
struct Nothing {
    uint64_t number;
    double fraction;
};

Nothing doNothing() {
    return {};
}

struct AttributeFunctions {
    Nothing (*first)() = doNothing;
    const uint32_t *(*find)(const Attributes *, uint32_t) = findAttribute;
    uint64_t (*count)(const Attributes *) = countAttributes;
    Nothing (*rest[13])() = {doNothing, doNothing, doNothing, doNothing, doNothing, doNothing, doNothing,
                             doNothing, doNothing, doNothing, doNothing, doNothing, doNothing};
};

const AttributeFunctions attributeFunctions;

/* What a setting of the game has for a number, or nullptr. */
const uint32_t *attributeOf(const Model &model, uint32_t id) {
    using Find = const uint32_t *(uintptr_t object, uint32_t id);
    constexpr uintptr_t findPlace = 0x8;
    const uintptr_t object = model.details.attributes;
    const auto find = memory::read<uintptr_t>(memory::readPointer(object) + findPlace);
    if (id == 0 || find < host()->imageBase || find >= addresses::codeEnd.get()) {
        return nullptr;
    }
    return reinterpret_cast<Find *>(find)(object, id);
}

/* The game fills these numbers in when it starts. */
void learnIds() {
    const uintptr_t place = addresses::settingAttributes.get();
    const AttributeIds found = {
        .control = memory::read<uint32_t>(place + controlPlace),
        .section = memory::read<uint32_t>(place + sectionPlace),
        .page = memory::read<uint32_t>(place + pagePlace),
        .title = memory::read<uint32_t>(place + titlePlace),
        .about = memory::read<uint32_t>(place + aboutPlace),
        .noDefault = memory::read<uint32_t>(place + noDefaultPlace),
    };
    ids = found;
    hasIds.store(found.control != 0 && found.section != 0 && attributeOf(toggleModel, found.page) &&
                 attributeOf(toggleModel, found.title));
}

/* Where exactly the game has them is not known for each version, but a setting with a range tells. */
void learnRanges() {
    constexpr uintptr_t furthest = 0x40;
    for (uintptr_t back = 0; back <= furthest; back += sizeof(uint32_t)) {
        const uintptr_t place = addresses::settingRanges.get() - back;
        const auto least = memory::read<uint32_t>(place + leastPlace);
        const auto most = memory::read<uint32_t>(place + mostPlace);
        const auto step = memory::read<uint32_t>(place + stepPlace);
        const uint32_t *const from = attributeOf(namesModel, least);
        const uint32_t *const to = attributeOf(namesModel, most);
        if (least != most && most != step && least != step && from && to && *from < *to &&
            attributeOf(namesModel, step)) {
            ids.least = least;
            ids.most = most;
            ids.step = step;
            hasRanges.store(true);
            return;
        }
    }
}

/* --- Rows ------------------------------------------------------------------------------------ */

uint32_t valueOf(const Row &row) {
    if (row.item->kind() == ItemKind::Toggle) {
        return row.item->toggle() ? 1 : 0;
    }
    return row.firstName + static_cast<uint32_t>(*row.item->choice().index);
}

/* What the player chose on the tab. */
void take(Row &row, uint32_t value) {
    const Item &item = *row.item;
    if (item.kind() == ItemKind::Toggle) {
        item.toggle() = value != 0;
    } else if (const auto index = static_cast<int32_t>(value - row.firstName); item.choice().names.contains(index)) {
        *item.choice().index = index;
    }
    item.changeFunction()(item);
}

void makeRow(Row &row, const Item &item, uint32_t section, uint32_t order) {
    row.item = &item;
    Attributes &attributes = row.attributes;
    attributes = {
        .functions = &attributeFunctions,
        .page = {tabPage},
        .title = {addText(item.label())},
        .about = {addText(item.explanation() ? item.explanation() : "")},
        .section = {section, order},
        .control = {controlToggle},
        .least = 0,
        .most = 0,
        .step = 1,
    };
    if (item.kind() == ItemKind::Choice) {
        const Names names = item.choice().names;
        row.firstName = addText(names[0]);
        attributes.control[0] = controlNames;
        attributes.control[1] = ownNames;
        attributes.least = row.firstName;
        attributes.most = row.firstName;
        for (int32_t i = 1; i < names.size(); i++) {
            attributes.most = addText(names[i]);
        }
    }
    row.shown = valueOf(row);
    row.value.store(row.shown);
}

int32_t textsFor(const Item &item) {
    return 2 + (item.kind() == ItemKind::Choice ? item.choice().names.size() : 0);
}

void makeRows(const SettingsTab &tab) {
    uint32_t order = 100;
    uint32_t section = 0;
    titleText = addText(tab.title);
    for (const Item &item : tab.items) {
        const int32_t room = mostTexts - static_cast<int32_t>(textCount.load());
        if (item.kind() == ItemKind::Section) {
            section = addText(item.label());
            order--;
        } else if ((item.kind() == ItemKind::Toggle || item.kind() == ItemKind::Choice) && item.isAvailable()) {
            if (rowCount == SettingsTab::mostRows || room < textsFor(item)) {
                tell("no room for ", item.label());
                continue;
            }
            makeRow(rows[rowCount], item, section, order);
            rowCount++;
        }
    }
}

/* Remembers one setting of each type that the game has. */
void learnModel(uintptr_t member) {
    const bool isAligned = member % sizeof(uintptr_t) == 0;
    if (!isAligned || (hasToggleModel.load() && hasNamesModel.load())) {
        return;
    }
    Model model = {};
    const uintptr_t setting = memory::readPointer(member);
    if (!memory::readBytes(setting, &model.setting, sizeof model.setting) ||
        !memory::readBytes(model.setting.details, &model.details, sizeof model.details)) {
        return;
    }
    if (!hasToggleModel.load() && model.details.name == hdrName && model.details.type == ValueType::Toggle) {
        toggleModel = model;
        learnIds();
        hasToggleModel.store(true);
    }
    if (!hasNamesModel.load() && model.details.name == hdrBrightnessName && model.details.type == ValueType::Number) {
        namesModel = model;
        learnRanges();
        hasNamesModel.store(true);
    }
}

void addRow(Row &row, const Registers &registers) {
    using Visit = uint64_t(uint64_t, const Member *, uint64_t, uint64_t, uint64_t, uint64_t);
    const Model &model = row.item->kind() == ItemKind::Toggle ? toggleModel : namesModel;
    if (row.setting.details == 0) {
        row.details = model.details;
        row.details.attributes = reinterpret_cast<uintptr_t>(&row.attributes);
        row.setting = model.setting;
        row.setting.details = reinterpret_cast<uintptr_t>(&row.details);
    }
    const Member member = {
        .setting = reinterpret_cast<uintptr_t>(&row.setting),
        .unknown = 0,
        .value = reinterpret_cast<uintptr_t>(&row.value),
    };
    auto *const visit = reinterpret_cast<Visit *>(host()->settingsPlaces.visitMember);
    visit(registers.rdi, &member, registers.rdx, registers.rcx, registers.r8, registers.r9);
}

/* Right at the start of the game's function, where nothing is in the vector registers that is still needed. So this may
 * call the game, and comes back here for each row. */
CodeHook::Next visitMember(Registers &registers) {
    learnModel(registers.rsi);
    if (!isPageWanted.load() || !hasToggleModel.load() || !hasNamesModel.load()) {
        return CodeHook::Next::GoOn;
    }
    if (memory::read<uint32_t>(registers.rdi + visitorPage) != tabPage || !isPageWanted.exchange(false)) {
        return CodeHook::Next::GoOn;
    }
    uint32_t added = 0;
    if (hasIds.load()) {
        for (Row &row : List<Row>(rows, rowCount)) {
            if (row.item->kind() == ItemKind::Toggle || hasRanges.load()) {
                addRow(row, registers);
                added++;
            }
        }
    }
    counts.rows.store(added);
    return CodeHook::Next::GoOn;
}

CodeHook::Next fillPage(Registers &registers) {
    const auto page = static_cast<uint32_t>(registers.rsi);
    isPageWanted.store(page == tabPage);
    if (page == tabPage) {
        counts.pages.store(counts.pages.load() + 1);
    }
    return CodeHook::Next::GoOn;
}

/* --- The tab --------------------------------------------------------------------------------- */

/* The game calls a function here itself, so nothing is in the vector registers either. */
CodeHook::Next addTab(Registers &registers) {
    using Count = uint32_t(uintptr_t list);
    using Allocate = Tab *(uint64_t size);
    using Begin = void(Tab * tab);
    using Add = void(uintptr_t list, Tab * tab);
    const SettingsPlaces &places = host()->settingsPlaces;
    const uintptr_t list = registers.r13;
    const uintptr_t selected = memory::readPointer(registers.rbp + static_cast<uintptr_t>(places.selectedPlace));
    const auto count = memory::read<uintptr_t>(memory::readPointer(list) + countTabs);
    if (!isTabWanted.load() || rowCount == 0 || selected == 0 || count < host()->imageBase ||
        count >= addresses::codeEnd.get()) {
        return CodeHook::Next::GoOn;
    }
    const uint32_t before = reinterpret_cast<Count *>(count)(list);
    Tab *const tab = reinterpret_cast<Allocate *>(places.allocate)(sizeof(Tab));
    if (!tab) {
        return CodeHook::Next::GoOn;
    }
    __builtin_memset(tab, 0, sizeof *tab);
    reinterpret_cast<Begin *>(places.beginTab)(tab);
    tab->zero = 0;
    tab->zero2 = 0;
    tab->zero3 = 0;
    tab->kind = places.tabKind;
    tab->innerKind = places.tabInnerKind;
    tab->page = tabPage;
    tab->id = tabId;
    tab->title = titleText;
    tab->pane = places.pane;
    tab->isSelected = memory::read<uint32_t>(selected) == before;
    reinterpret_cast<Add *>(places.addTab)(list, tab);
    counts.tabs.store(counts.tabs.load() + 1);
    return CodeHook::Next::GoOn;
}

/* The starts of these functions: push rbp; mov rbp, rsp; push r15 */
constexpr CodeHook textHook({0x55, 0x48, 0x89, 0xe5, 0x41, 0x57}, findText);
constexpr CodeHook visitHook({0x55, 0x48, 0x89, 0xe5, 0x41, 0x57}, visitMember);
constexpr CodeHook pageHook({0x55, 0x48, 0x89, 0xe5, 0x41, 0x57}, fillPage);
/* mov rax, [r13]; mov rdi, r13 */
constexpr CodeHook tabHook({0x49, 0x8b, 0x45, 0x00, 0x4c, 0x89, 0xef}, addTab);

bool isPossible() {
    return host()->settingsPlaces.isKnown() && addresses::textPlain.isKnown() &&
           addresses::settingAttributes.isKnown() && addresses::settingRanges.isKnown();
}

bool installHooks() {
    const SettingsPlaces &places = host()->settingsPlaces;
    if (tabHook.isInstalledAt(places.tabs)) {
        return true;
    }
    textHook.installAt(places.findText);
    visitHook.installAt(places.visitMember);
    pageHook.installAt(places.fillPage);
    if (!textHook.isInstalledAt(places.findText) || !visitHook.isInstalledAt(places.visitMember) ||
        !pageHook.isInstalledAt(places.fillPage)) {
        return false;
    }
    tabHook.installAt(places.tabs);
    return false;
}

bool isNew(const Atomic<uint32_t> &count, uint32_t &told) {
    const uint32_t before = told;
    told = count.load();
    return told != before;
}

void tellCounts() {
    if (isNew(counts.tabs, toldTabs)) {
        tell("added to the game's settings");
    }
    if (isNew(counts.pages, toldPages)) {
        const auto found = [](const Atomic<bool> &thing) { return thing.load() ? "found" : "MISSING"; };
        tell("opened, rows ", counts.rows.load(), " of ", rowCount, ", switch ", found(hasToggleModel), ", list ",
             found(hasNamesModel), ", numbers ", found(hasIds), ", ranges ", found(hasRanges));
        tell("numbers ", Hex{ids.control}, " ", Hex{ids.section}, " ", Hex{ids.page}, " ", Hex{ids.title}, " ",
             Hex{ids.about}, " ", Hex{ids.noDefault}, " ", Hex{ids.least}, " ", Hex{ids.most}, " ", Hex{ids.step});
    }
}

void mirror(Row &row) {
    const uint32_t there = row.value.load();
    if (there != row.shown) {
        take(row, there);
        row.shown = there;
    }
    const uint32_t here = valueOf(row);
    if (here != row.shown && row.value.replace(row.shown, here)) {
        row.shown = here;
    }
}

} // namespace

void resetSettingsTab() {
    textCount.store(0);
    rowCount = 0;
    isMade = false;
    hasToggleModel.store(false);
    hasNamesModel.store(false);
    hasIds.store(false);
    hasRanges.store(false);
    isPageWanted.store(false);
    isTabWanted.store(false);
    counts.tabs.store(0);
    counts.pages.store(0);
    counts.rows.store(0);
    toldTabs = 0;
    toldPages = 0;
    ids = {};
    for (Row &row : rows) {
        row.setting = {};
    }
}

void updateSettingsTab() {
    const SettingsTab *const tab = menuDefinition.settingsTab;
    if (!tab || !isPossible() || (!isMade && !tab->isWanted)) {
        return;
    }
    if (!isMade) {
        makeRows(*tab);
        isMade = true;
    }
    for (Row &row : List<Row>(rows, rowCount)) {
        mirror(row);
    }
    isTabWanted.store(tab->isWanted && installHooks());
    tellCounts();
}

SettingsTabState settingsTabState() {
    if (!isPossible()) {
        return SettingsTabState::Impossible;
    }
    return isTabWanted.load() ? SettingsTabState::Ready : SettingsTabState::Off;
}

void writeSettingsTab(TextWriter &out) {
    using Missing = SettingsPlaces::Missing;
    const SettingsPlaces &places = host()->settingsPlaces;
    if (!isPossible()) {
        switch (places.missing) {
        case Missing::Code:
            out.append("the game hides its code");
            break;
        case Missing::Tabs:
            out.append("no place for tabs found");
            break;
        case Missing::Page:
            out.append("no place for pages found");
            break;
        case Missing::Text:
            out.append("no place for texts found");
            break;
        case Missing::Nothing:
            out.append("not in this version");
            break;
        }
        return;
    }
    if (textHook.isRefusedAt(places.findText) || visitHook.isRefusedAt(places.visitMember) ||
        pageHook.isRefusedAt(places.fillPage) || tabHook.isRefusedAt(places.tabs)) {
        out.append("refused by the game");
    } else if (!isTabWanted.load()) {
        out.append(menuDefinition.settingsTab->isWanted ? "waiting" : "off");
    } else if (counts.tabs.load() == 0) {
        out.append("ready, open the settings");
    } else {
        out.append("shown ", counts.tabs.load(), "x, opened ", counts.pages.load(), "x, rows ", counts.rows.load());
    }
}

} // namespace ol
