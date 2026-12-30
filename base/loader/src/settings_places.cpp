#include "ol_loader/settings_places.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ol_loader/code_pattern.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

/* How these three functions of the game start. Others start in the same way, so what they do has to tell. */
constexpr CodePattern findTextCode("55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 ec ?? 49 89 cf 49 89 fe 89 75 ??");
constexpr CodePattern fillPageCode("55 48 89 e5 41 57 41 56 41 55 41 54 53 48 81 ec ?? ?? 00 00 4c 8b 2d ?? ?? ?? ?? "
                                   "41 89 f7");
constexpr CodePattern visitMemberCode("55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 ec ??");

/* What a hook needs at the start of a function. */
constexpr CodePattern hookedCode("55 48 89 e5 41 57");

/* Adding one tab, which the game does several times in a row:
 *
 *     count = list->count(); tab = allocate(0x40); begin(tab); tab->... = ...; tab->isSelected = count == selected;
 *     add(list, tab);
 */
constexpr CodePattern
    addTabCode("49 8b 45 00 4c 89 ef ff 90 80 00 00 00 48 8b 4d ?? bf 40 00 00 00 41 89 c7 8b 19 e8 ?? ?? ?? ?? "
               "48 85 c0 74 ?? 48 89 c7 c5 f8 57 c0 31 c9 c5 f8 11 00 48 89 48 10 49 89 c4 e8 ?? ?? ?? ?? "
               "c5 f8 10 05 ?? ?? ?? ?? b8 00 00 00 00 44 39 fb 4c 89 ef 4c 89 e6 49 89 44 24 18 48 8d 05 ?? ?? ?? ?? "
               "41 c7 44 24 20 00 00 00 00 41 c6 44 24 24 00 49 89 04 24 48 8d 05 ?? ?? ?? ?? 49 89 44 24 10 "
               "c4 c1 78 11 44 24 28 41 0f 94 44 24 38 e8 ?? ?? ?? ??");

/* In that code, where the parts that differ are. */
constexpr size_t selectedByte = 0x10;
constexpr size_t allocateDistance = 0x1c;
constexpr size_t beginDistance = 0x3a;
constexpr size_t partsDistance = 0x42;
constexpr size_t kindDistance = 0x5c;
constexpr size_t innerKindDistance = 0x76;
constexpr size_t addDistance = 0x8d;
static_assert(addTabCode.size() == addDistance + sizeof(int32_t));

/* Something like it, to tell what is there when the game has none of the above. */
constexpr CodePattern similarCode("bf 40 00 00 00 41 89 c7 8b 19 e8");

/* What tells the tabs apart. */
struct TabParts {
    uint32_t page;
    uint32_t id;
    uint32_t title;
    uint32_t pane;
};

constexpr uint32_t audioPage = 0xB86613FF;

struct TabCode {
    uint64_t place = 0;
    std::array<uint8_t, addTabCode.size()> code = {};
    TabParts parts = {};

    /* Where a distance in the code leads. It counts from its own end. */
    [[nodiscard]] uint64_t target(size_t distancePlace) const {
        int32_t distance = 0;
        std::memcpy(&distance, &code[distancePlace], sizeof distance);
        return place + distancePlace + sizeof distance + static_cast<uint64_t>(int64_t{distance});
    }

    [[nodiscard]] bool isLike(const TabCode &other) const {
        return code[selectedByte] == other.code[selectedByte] &&
               std::ranges::all_of(
                   std::array{allocateDistance, beginDistance, kindDistance, innerKindDistance, addDistance},
                   [&](size_t distance) { return target(distance) == other.target(distance); });
    }
};

struct Found {
    std::vector<uint64_t> texts;
    std::vector<uint64_t> pages;
    std::vector<TabCode> tabs;
    std::vector<uint64_t> similar;
};

/* Reads the code in large pieces, each with the start of the next one, so that nothing is cut in two. */
class CodeReader {
  public:
    static constexpr size_t pieceSize = 0x100000;
    static constexpr size_t overlap = CodePattern::mostBytes;

    CodeReader(const Process &process, uint64_t start, uint64_t end) : process_(process), next_(start), end_(end) {}

    bool readNext() {
        while (next_ < end_) {
            place_ = next_;
            code_.resize(std::min<uint64_t>(pieceSize + overlap, end_ - next_));
            next_ += pieceSize;
            if (process_.readBytes(place_, code_)) {
                return true;
            }
            log("settings: the code at ", Hex{place_}, " cannot be read");
        }
        return false;
    }

    /* Calls `use` with the address and the code of each place that fits. */
    template <typename Use> void forEach(const CodePattern &pattern, const Use &use) const {
        for (auto at = pattern.find(code_); at && *at < pieceSize; at = pattern.find(code_, *at + 1)) {
            use(place_ + *at, std::span<const uint8_t>(code_).subspan(*at, pattern.size()));
        }
    }

    [[nodiscard]] uint64_t place() const { return place_; }
    [[nodiscard]] std::span<const uint8_t> code() const { return code_; }

  private:
    const Process &process_;
    std::vector<uint8_t> code_;
    uint64_t place_ = 0;
    uint64_t next_;
    uint64_t end_;
};

/* Where the distance at `at` in this code leads, when the instruction ends `after` bytes behind it. */
uint64_t targetOf(std::span<const uint8_t> code, uint64_t place, size_t at, size_t after = 0) {
    int32_t distance = 0;
    std::memcpy(&distance, &code[at], sizeof distance);
    return place + at + sizeof distance + after + static_cast<uint64_t>(int64_t{distance});
}

/* Counts the calls that get a variable of the game as their first argument:
 *
 *     lea rdi, [rip + variable]  or  mov rdi, [rip + variable];  ...;  call function
 */
class CallsWith {
  public:
    explicit CallsWith(uint64_t variable) : variable_(variable) {}

    void look(std::span<const uint8_t> code, uint64_t place) {
        constexpr size_t loadSize = 7;
        constexpr size_t distancePlace = 3;
        constexpr size_t callSize = 5;
        constexpr size_t furthest = 48;
        const size_t end = std::min(code.size(), CodeReader::pieceSize);
        for (size_t at = 0; at + loadSize <= end; at++) {
            const bool isLoad =
                code[at] == 0x48 && (code[at + 1] == 0x8d || code[at + 1] == 0x8b) && code[at + 2] == 0x3d;
            if (!isLoad || targetOf(code, place, at + distancePlace) != variable_) {
                continue;
            }
            for (size_t next = at + loadSize; next < at + furthest && next + callSize <= code.size(); next++) {
                if (code[next] == 0xe8) {
                    calls_[targetOf(code, place, next + 1)]++;
                    break;
                }
            }
        }
    }

    [[nodiscard]] uint32_t to(uint64_t function) const {
        const auto found = calls_.find(function);
        return found != calls_.end() ? found->second : 0;
    }

    [[nodiscard]] const std::unordered_map<uint64_t, uint32_t> &all() const { return calls_; }

  private:
    uint64_t variable_;
    std::unordered_map<uint64_t, uint32_t> calls_;
};

Found search(const Process &process, uint64_t start, uint64_t end, CallsWith &textCalls) {
    Found found;
    CodeReader reader(process, start, end);
    while (reader.readNext()) {
        textCalls.look(reader.code(), reader.place());
        reader.forEach(findTextCode, [&](uint64_t place, auto) { found.texts.push_back(place); });
        reader.forEach(fillPageCode, [&](uint64_t place, auto) { found.pages.push_back(place); });
        reader.forEach(similarCode, [&](uint64_t place, auto) { found.similar.push_back(place); });
        reader.forEach(addTabCode, [&](uint64_t place, std::span<const uint8_t> code) {
            TabCode tab = {.place = place};
            std::ranges::copy(code, tab.code.begin());
            tab.parts = process.read<TabParts>(tab.target(partsDistance)).value_or(TabParts{});
            found.tabs.push_back(tab);
        });
    }
    return found;
}

/* --- Choosing among those that look the same ------------------------------------------------- */

/* The one that the game calls with its texts, more often than any other. When none starts as expected, that alone has
 * to tell. */
uint64_t chooseText(const Process &process, const std::vector<uint64_t> &texts, const CallsWith &calls) {
    constexpr uint32_t often = 20;
    if (texts.empty() && !calls.all().empty()) {
        const auto &[place, count] =
            *std::ranges::max_element(calls.all(), {}, [](const auto &call) { return call.second; });
        std::array<uint8_t, hookedCode.size()> code = {};
        return count >= often && process.readBytes(place, code) && hookedCode.fits(code) ? place : 0;
    }
    uint64_t best = 0;
    uint32_t most = 0;
    bool isOnly = true;
    for (const uint64_t place : texts) {
        const uint32_t count = calls.to(place);
        if (count >= most) {
            isOnly = count != most || best == 0;
            best = place;
            most = count;
        }
    }
    return isOnly ? best : 0;
}

struct PageCode {
    uint64_t fill = 0;
    uint64_t visit = 0;
    int32_t score = 0;
};

/* Whether an instruction in this code has the address of this variable. A small number may come after the distance. */
bool uses(std::span<const uint8_t> code, uint64_t place, uint64_t variable) {
    for (size_t at = 0; at + sizeof(int32_t) <= code.size(); at++) {
        for (const size_t after : {0, 1, 4}) {
            if (targetOf(code, place, at, after) == variable) {
                return true;
            }
        }
    }
    return false;
}

/* fillPage hands the function that visits a setting to the one that goes through all of them, and the compiler puts
 * the two next to each other. That function asks each setting for its page. */
PageCode lookAtPage(const Process &process, uint64_t fillPage, const SettingsSearch &search) {
    constexpr size_t searched = 0x3000;
    constexpr int32_t asksForPage = 4;
    constexpr int32_t isNamed = 2;
    std::vector<uint8_t> code(std::min<uint64_t>(searched, search.end - fillPage));
    if (!process.readBytes(fillPage, code)) {
        return {};
    }
    std::vector<size_t> starts;
    for (auto at = visitMemberCode.find(code, 1); at; at = visitMemberCode.find(code, *at + 1)) {
        starts.push_back(*at);
    }
    std::vector<uint64_t> named;
    constexpr size_t addressSize = 7; /* lea register, [rip + distance] */
    const size_t functionEnd = starts.empty() ? code.size() : starts.front();
    for (size_t at = 0; at + addressSize <= functionEnd; at++) {
        if ((code[at] == 0x48 || code[at] == 0x4c) && code[at + 1] == 0x8d && (code[at + 2] & 0xc7U) == 0x05) {
            named.push_back(targetOf(code, fillPage, at + 3));
        }
    }
    PageCode best = {.fill = fillPage};
    for (size_t i = 0; i < starts.size(); i++) {
        const size_t end = i + 1 < starts.size() ? starts[i + 1] : code.size();
        const uint64_t place = fillPage + starts[i];
        int32_t score = 0;
        if (std::ranges::find(named, place) != named.end()) {
            score += isNamed;
        }
        if (uses(std::span(code).subspan(starts[i], end - starts[i]), place, search.pageAttribute)) {
            score += asksForPage;
        }
        if (score == best.score) {
            best.visit = 0; /* cannot tell which */
        } else if (score > best.score) {
            best.visit = place;
            best.score = score;
        }
    }
    return best;
}

/* The one that looks most like it, near the code for the tabs. */
PageCode choosePage(const Process &process, const std::vector<uint64_t> &pages, uint64_t tabs,
                    const SettingsSearch &search) {
    constexpr uint64_t near = 0x400000;
    PageCode best;
    bool isOnly = false;
    for (const uint64_t place : pages) {
        PageCode page = lookAtPage(process, place, search);
        if (page.visit == 0) {
            continue;
        }
        page.score += (place > tabs ? place - tabs : tabs - place) < near ? 1 : 0;
        if (page.score >= best.score) {
            isOnly = page.score != best.score;
            best = page;
        }
    }
    return isOnly ? best : PageCode{};
}

void logBytes(const Process &process, uint64_t start, uint64_t place, size_t size) {
    std::vector<uint8_t> bytes(size);
    if (!process.readBytes(place, bytes)) {
        return;
    }
    std::string text;
    for (const uint8_t byte : bytes) {
        constexpr std::string_view digits = "0123456789abcdef";
        text += digits[byte >> 4U];
        text += digits[byte & 0xfU];
    }
    log("settings: at +", Hex{place - start}, " ", text);
}

/* What helps to find them the next time. */
void logDiagnosis(const Process &process, const SettingsSearch &search, const Found &found,
                  const CallsWith &textCalls) {
    constexpr size_t mostShown = 6;
    const uint64_t start = search.start;
    for (const uint64_t place : found.texts | std::views::take(mostShown)) {
        log("settings: the text function may be at +", Hex{place - start}, ", calls ", textCalls.to(place));
    }
    size_t shown = 0;
    for (const auto &[place, count] : textCalls.all()) {
        constexpr uint32_t often = 20;
        if (count >= often && shown++ < mostShown) {
            log("settings: called ", count, " times with the texts: +", Hex{place - start});
            logBytes(process, start, place, 0x40);
        }
    }
    shown = 0;
    for (const uint64_t place : found.pages) {
        const PageCode page = lookAtPage(process, place, search);
        if (page.score > 0 && shown++ < mostShown) {
            log("settings: the page function may be at +", Hex{place - start}, ", score ", page.score, ", visit +",
                Hex{page.visit != 0 ? page.visit - start : 0});
        }
    }
    for (const TabCode &tab : found.tabs | std::views::take(mostShown * 3)) {
        log("settings: a tab at +", Hex{tab.place - start}, ", page ", Hex{tab.parts.page}, ", pane ",
            Hex{tab.parts.pane}, ", add +", Hex{tab.target(addDistance) - start});
    }
    if (found.tabs.empty()) {
        constexpr size_t before = 0x11;
        constexpr size_t shownBytes = 0xa0;
        for (const uint64_t place : found.similar | std::views::take(mostShown)) {
            logBytes(process, start, place - before, shownBytes);
        }
    }
}

struct ChosenTab {
    const TabCode *audio = nullptr;
    const TabCode *next = nullptr; /* the tab after it, so that a new one comes between the two */
};

/* Other menus of the game may add theirs in the same way, but not to the same list. */
ChosenTab chooseTab(const std::vector<TabCode> &tabs) {
    const auto audio = std::ranges::find(tabs, audioPage, [](const TabCode &tab) { return tab.parts.page; });
    if (audio == tabs.end()) {
        return {};
    }
    constexpr uint64_t functionSize = 0x2000;
    const auto next = std::find_if(std::next(audio), tabs.end(), [&](const TabCode &tab) {
        return tab.isLike(*audio) && tab.place - audio->place < functionSize;
    });
    return {.audio = &*audio, .next = next != tabs.end() ? &*next : &*audio};
}

} // namespace

SettingsPlaces findSettingsPlaces(const Process &process, const SettingsSearch &search) {
    using Clock = std::chrono::steady_clock;
    using Missing = SettingsPlaces::Missing;
    const uint64_t start = search.start;
    const Clock::time_point before = Clock::now();
    CallsWith textCalls(search.textFiles);
    const Found found = loader::search(process, start, search.end, textCalls);
    const ChosenTab tab = chooseTab(found.tabs);
    const PageCode page = choosePage(process, found.pages, tab.audio ? tab.audio->place : 0, search);
    const uint64_t text = chooseText(process, found.texts, textCalls);
    const auto passed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - before);
    log("settings: found ", found.texts.size(), " text, ", found.pages.size(), " page and ", found.tabs.size(),
        " tab places in ", passed.count(), " ms");
    const Missing missing = !tab.audio        ? Missing::Tabs
                            : page.visit == 0 ? Missing::Page
                            : text == 0       ? Missing::Text
                                              : Missing::Nothing;
    if (missing != Missing::Nothing) {
        logDiagnosis(process, search, found, textCalls);
        log("settings: the menu cannot add a tab to those of this copy of the game");
        return {.missing = missing};
    }
    const SettingsPlaces places = {
        .findText = text,
        .fillPage = page.fill,
        .visitMember = page.visit,
        .allocate = tab.audio->target(allocateDistance),
        .beginTab = tab.audio->target(beginDistance),
        .addTab = tab.audio->target(addDistance),
        .tabs = tab.next->place,
        .selectedPlace = static_cast<int8_t>(tab.audio->code[selectedByte]),
        .tabKind = tab.audio->target(kindDistance),
        .tabInnerKind = tab.audio->target(innerKindDistance),
        .pane = tab.audio->parts.pane,
        .missing = missing,
    };
    log("settings: text +", Hex{places.findText - start}, " (", textCalls.to(text), " calls), page +",
        Hex{places.fillPage - start}, " (score ", page.score, "), visit +", Hex{places.visitMember - start}, ", tab +",
        Hex{places.tabs - start});
    return places;
}

} // namespace ol::loader
