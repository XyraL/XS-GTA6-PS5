#include "check.hpp"

#include "ol_loader/code_pattern.hpp"
#include "ol_loader/settings_places.hpp"

#include <cstring>
#include <iterator>
#include <span>
#include <string>
#include <vector>

using namespace ol;
using namespace ol::loader;

namespace {

using Missing = SettingsPlaces::Missing;

/* The code of a game, as far as this matters. */
class FakeCode {
  public:
    static constexpr size_t text = 0x1000;
    static constexpr size_t otherVisit = 0x250000;
    static constexpr size_t page = 0xffff0; /* where the loader starts a new piece */
    static constexpr size_t visit = page + 0x11b0;
    static constexpr size_t tabs = 0x180000;
    static constexpr size_t tabSize = 0x91;
    static constexpr size_t parts = 0x200000;
    static constexpr size_t textFiles = 0x2f0000;
    static constexpr size_t pageAttribute = 0x2f1000;
    static constexpr uint32_t pane = 0xE4DF46D5;

    FakeCode() : bytes_(0x300000, 0xcc) {
        put(text, "55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 ec 48 49 89 cf 49 89 fe 89 75 d0");
        put(page, "55 48 89 e5 41 57 41 56 41 55 41 54 53 48 81 ec 18 02 00 00 4c 8b 2d 11 22 33 44 41 89 f7");
        put(page + 0x400, "4c 8d 0d");
        putDistance(page + 0x403, visit);
        put(page + 0x420, "48 8d 05");
        putDistance(page + 0x423, parts);
        putVisit(visit - 0x200); /* another function that starts in the same way */
        putVisit(visit);
        putVisit(otherVisit);
        const uint32_t pages[] = {0x11111111, 0xB86613FF, 0x22222222};
        for (size_t i = 0; i < std::size(pages); i++) {
            putTab(i, pages[i]);
        }
    }

    void putVisit(size_t place) { put(place, "55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 ec 18"); }

    void putTab(size_t i, uint32_t page) {
        const size_t place = tabs + (i * tabSize);
        put(place, "49 8b 45 00 4c 89 ef ff 90 80 00 00 00 48 8b 4d a8 bf 40 00 00 00 41 89 c7 8b 19 e8 00 00 00 00 "
                   "48 85 c0 74 6c 48 89 c7 c5 f8 57 c0 31 c9 c5 f8 11 00 48 89 48 10 49 89 c4 e8 00 00 00 00 "
                   "c5 f8 10 05 00 00 00 00 b8 00 00 00 00 44 39 fb 4c 89 ef 4c 89 e6 49 89 44 24 18 48 8d 05 00 00 "
                   "00 00 41 c7 44 24 20 00 00 00 00 41 c6 44 24 24 00 49 89 04 24 48 8d 05 00 00 00 00 49 89 44 24 "
                   "10 c4 c1 78 11 44 24 28 41 0f 94 44 24 38 e8 00 00 00 00");
        putDistance(place + 0x1c, 0x100);
        putDistance(place + 0x3a, 0x200);
        putDistance(place + 0x42, parts + (i * 0x10));
        putDistance(place + 0x5c, 0x300);
        putDistance(place + 0x76, 0x400);
        putDistance(place + 0x8d, 0x500);
        const uint32_t tab[] = {page, 1, 2, pane};
        std::memcpy(&bytes_[parts + (i * 0x10)], tab, sizeof tab);
    }

    void put(size_t place, const char *hex) {
        for (const char *at = hex; *at != '\0'; at += at[2] == ' ' ? 3 : 2) {
            bytes_[place++] = static_cast<uint8_t>(std::stoi(std::string(at, 2), nullptr, 16));
        }
    }

    void putDistance(size_t place, size_t target) {
        const auto distance = static_cast<int32_t>(target) - static_cast<int32_t>(place + 4);
        std::memcpy(&bytes_[place], &distance, sizeof distance);
    }

    [[nodiscard]] uint64_t at(size_t place) const { return reinterpret_cast<uint64_t>(bytes_.data()) + place; }

    /* Another function that starts as the one that makes a page does, and hands on the one after it. */
    void putPage(size_t place) {
        put(place, "55 48 89 e5 41 57 41 56 41 55 41 54 53 48 81 ec 98 01 00 00 4c 8b 2d 11 22 33 44 41 89 f7");
        put(place + 0x100, "48 8d 15");
        putDistance(place + 0x103, place + 0x800);
        putVisit(place + 0x800);
    }

    void putText(size_t place) {
        put(place, "55 48 89 e5 41 57 41 56 41 55 41 54 53 48 83 ec 58 49 89 cf 49 89 fe 89 75 c0");
    }

    /* lea rdi, [rip + the texts]; mov esi, 0x12345678; call */
    void putTextCall(size_t place, size_t function) {
        put(place, "48 8d 3d 00 00 00 00 be 78 56 34 12 e8");
        putDistance(place + 3, textFiles);
        putDistance(place + 13, function);
    }

    /* mov esi, [rip + the number for the page of a setting] */
    void putPageQuestion(size_t place) {
        put(place, "8b 35");
        putDistance(place + 2, pageAttribute);
    }

    [[nodiscard]] SettingsPlaces find() const {
        return findSettingsPlaces(
            Process(1),
            {.start = at(0), .end = at(bytes_.size()), .textFiles = at(textFiles), .pageAttribute = at(pageAttribute)});
    }

  private:
    std::vector<uint8_t> bytes_;
};

} // namespace

TEST(findsCodeWithBytesThatMayDiffer) {
    constexpr CodePattern pattern("01 ?? 03");
    const std::vector<uint8_t> code = {1, 1, 2, 3, 1, 9, 3, 1, 1};
    CHECK_EQUAL(pattern.size(), 3U);
    CHECK_EQUAL(pattern.find(code).value_or(99), 1U);
    CHECK_EQUAL(pattern.find(code, 2).value_or(99), 4U);
    CHECK(!pattern.find(code, 5));
    CHECK(!pattern.find(std::span(code).first(2)));
}

TEST(findsWhereTheGameMakesItsSettings) {
    const FakeCode code;
    const SettingsPlaces places = code.find();
    CHECK(places.isKnown());
    CHECK_EQUAL(places.findText, code.at(FakeCode::text));
    CHECK_EQUAL(places.fillPage, code.at(FakeCode::page));
    CHECK_EQUAL(places.visitMember, code.at(FakeCode::visit));
    CHECK_EQUAL(places.tabs, code.at(FakeCode::tabs + (2 * FakeCode::tabSize)));
    CHECK_EQUAL(places.allocate, code.at(0x100));
    CHECK_EQUAL(places.beginTab, code.at(0x200));
    CHECK_EQUAL(places.tabKind, code.at(0x300));
    CHECK_EQUAL(places.tabInnerKind, code.at(0x400));
    CHECK_EQUAL(places.addTab, code.at(0x500));
    CHECK_EQUAL(places.selectedPlace, -0x58);
    CHECK_EQUAL(places.pane, FakeCode::pane);
    CHECK(places.missing == Missing::Nothing);
}

/* A game this large has many functions that start in the same way. */
TEST(tellsFunctionsThatLookTheSameApart) {
    FakeCode code;
    for (size_t i = 0; i < 20; i++) {
        code.putText(0x3000 + (i * 0x100));
        code.putPage(0x20000 + (i * 0x4000));
    }
    CHECK(!code.find().isKnown());
    code.putTextCall(0x1800, 0x3000);
    code.putTextCall(0x1900, FakeCode::text);
    code.putTextCall(0x1a00, FakeCode::text);
    CHECK(code.find().missing == Missing::Page);
    code.putPageQuestion(FakeCode::visit + 0x40);
    const SettingsPlaces places = code.find();
    CHECK_EQUAL(places.findText, code.at(FakeCode::text));
    CHECK_EQUAL(places.fillPage, code.at(FakeCode::page));
    CHECK_EQUAL(places.visitMember, code.at(FakeCode::visit));
}

TEST(findsTheTextsByTheirCallsAlone) {
    FakeCode code;
    code.put(FakeCode::text + 6, "53 50");
    CHECK(code.find().missing == Missing::Text);
    for (size_t i = 0; i < 30; i++) {
        code.putTextCall(0x3000 + (i * 0x40), FakeCode::text);
    }
    CHECK_EQUAL(code.find().findText, code.at(FakeCode::text));
}

/* Another menu of the game that adds its tabs with the same code. */
TEST(leavesTheTabsOfOtherMenusAlone) {
    FakeCode code;
    code.putDistance(FakeCode::tabs + 0x8d, 0x600);
    CHECK_EQUAL(code.find().tabs, code.at(FakeCode::tabs + (2 * FakeCode::tabSize)));
    code.putDistance(FakeCode::tabs + (2 * FakeCode::tabSize) + 0x8d, 0x600);
    CHECK_EQUAL(code.find().tabs, code.at(FakeCode::tabs + FakeCode::tabSize));
    CHECK_EQUAL(code.find().addTab, code.at(0x500));
}

TEST(leavesAGameAloneWhoseSettingsDiffer) {
    FakeCode twoTexts;
    twoTexts.putText(0x3000);
    CHECK(!twoTexts.find().isKnown());
    CHECK(twoTexts.find().missing == Missing::Text);

    FakeCode noAudio;
    noAudio.putTab(1, 0x33333333);
    CHECK(!noAudio.find().isKnown());

    FakeCode noPage;
    noPage.put(FakeCode::page, "90 90");
    CHECK(!noPage.find().isKnown());
    CHECK(noPage.find().missing == Missing::Page);

    FakeCode noTabs;
    for (size_t i = 0; i < 3; i++) {
        noTabs.put(FakeCode::tabs + (i * FakeCode::tabSize), "90 90");
    }
    CHECK(!noTabs.find().isKnown());
    CHECK_EQUAL(noTabs.find().findText, 0U);
    CHECK(noTabs.find().missing == Missing::Tabs);
}
