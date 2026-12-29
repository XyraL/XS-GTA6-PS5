#include "check.hpp"
#include "game.hpp"

#include "core/script_box.hpp"

#include "ol/ol.hpp"

#include <cstring>
#include <string>

using namespace ol;

namespace {

ScriptBox &box() {
    return test::game.host.shared->scripts;
}

/* What the loader found in the folder. */
void put(uint32_t file, const char *name, const std::string &text) {
    ScriptBox::File &place = box().files[file];
    place = {};
    std::strcpy(place.name, name);
    place.start = file * 100;
    place.size = static_cast<uint32_t>(text.size());
    std::memcpy(box().text + place.start, text.data(), text.size());
    box().count = file + 1;
}

std::string textOf(int32_t script) {
    const List<const char> text = ScriptFiles::text(script);
    return {text.begin(), static_cast<size_t>(text.size())};
}

} // namespace

TEST(scriptsAreThereAfterAReading) {
    test::start();
    CHECK_EQUAL(ScriptFiles::count(), 0);
    ScriptFiles::read();
    CHECK(ScriptFiles::isReading());
    put(0, "one", "print(1)");
    put(1, "two", "");
    CHECK_EQUAL(ScriptFiles::count(), 0);
    CHECK_EQUAL(ScriptFiles::text(0).size(), 0);
    box().list = box().wanted;
    CHECK(!ScriptFiles::isReading());
    CHECK_EQUAL(ScriptFiles::count(), 2);
    CHECK_EQUAL(std::string(ScriptFiles::name(1)), "two");
    CHECK_EQUAL(textOf(0), "print(1)");
    CHECK_EQUAL(textOf(1), "");
    CHECK_EQUAL(std::string(ScriptFiles::name(2)), "");
    CHECK_EQUAL(ScriptFiles::text(-1).size(), 0);
}

TEST(aChangeInTheFolderIsNoticedOnce) {
    test::start();
    ScriptFiles::read();
    box().list = box().wanted;
    CHECK(!ScriptFiles::haveChanged());
    box().changes++;
    CHECK(ScriptFiles::haveChanged());
    ScriptFiles::read();
    CHECK(!ScriptFiles::haveChanged());
}

/* What is in the shared memory is never trusted blindly. */
TEST(aScriptWithAProblemHasNoText) {
    test::start();
    ScriptFiles::read();
    put(0, "large", "x");
    put(1, "far", "x");
    box().files[0].problem = ScriptBox::Problem::TooLarge;
    box().files[1].start = ScriptBox::textSize - 1;
    box().files[1].size = 2;
    box().list = box().wanted;
    CHECK(ScriptFiles::problem(0) == ScriptFiles::Problem::TooLarge);
    CHECK_EQUAL(ScriptFiles::text(0).size(), 0);
    CHECK(ScriptFiles::problem(1) == ScriptFiles::Problem::NotReadable);
    CHECK_EQUAL(ScriptFiles::text(1).size(), 0);
}
