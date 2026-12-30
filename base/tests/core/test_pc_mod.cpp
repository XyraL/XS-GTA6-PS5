#include "check.hpp"
#include "fake_files.hpp"
#include "fake_mod_room.hpp"
#include "menu.hpp"
#include "ol/pc_mod.hpp"

#include <string>
#include <vector>

/* A real mod for the PC, built from pc_mod/engine.c, runs here with our own functions in place of those of Windows. */

using namespace ol;

namespace {

constexpr uint8_t engine[] = {
#include "pc_mod/engine.inc"
};

int steps;
std::string wrong;
int64_t now;

void OL_PC report(const char *what, int line) {
    wrong += "engine.c:" + std::to_string(line) + ": " + what + "\n";
}

void OL_PC step(int number) {
    steps = number;
}

void useHook() {
    static const PcFunction functions[] = {pcFunction("report", report), pcFunction("step", step)};
    setPcHook(functions);
}

/* 60 frames are a second. */
void run(int32_t frames) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame();
        FakeFiles::answer();
        now += 17;
        test::game.clock += 17'000;
        runPcMods(now);
    }
}

void begin() {
    test::start();
    FakeFiles::clear();
    FakeModRoom::use();
    useHook();
    for (int32_t i = 0; i < mostPcMods; i++) {
        stopPcMod(i);
    }
    for (int32_t key = 0; key < pcKeyCount; key++) {
        setPcKey(key, false);
    }
    steps = 0;
    wrong.clear();
}

int32_t startEngine(List<const uint8_t> file, std::string &problem) {
    char text[160] = {};
    const int32_t mod = startPcMod("engine.dll", file, text);
    problem = text;
    return mod;
}

} // namespace

TEST(runsAModForThePc) {
    begin();
    FakeFiles::mods()["engine.ini"] = "; a comment\r\n[numbers]\r\nSpeed = 88\r\n\r\n[Names]\r\ncar=\"Banshee\"\r\n";
    std::string problem;
    const int32_t mod = startEngine(engine, problem);
    CHECK_EQUAL(problem, "");
    CHECK_EQUAL(mod, 0);
    run(90);
    CHECK_EQUAL(std::string(problemOfPcMod(mod)), "");
    CHECK_EQUAL(wrong, "");
    CHECK_EQUAL(steps, 2);

    /* It waits for F7. */
    setPcKey(0x76, true);
    run(5);
    CHECK_EQUAL(steps, 3);
    /* Then it calls a function that is not there. */
    CHECK_EQUAL(std::string(problemOfPcMod(mod)), "It needs SomethingOfNoUse, which does not work here");
    stopPcMod(mod);
    run(60);
    CHECK(FakeFiles::mods()["engine.ini"].find("99") != std::string::npos);
    CHECK_EQUAL(FakeFiles::mods()["notes.txt"], "first\r\nsecond\r\n");
}

TEST(runsAModAgainAfterItWasStopped) {
    begin();
    std::string problem;
    for (int32_t i = 0; i < 40; i++) {
        const int32_t mod = startEngine(engine, problem);
        CHECK_EQUAL(mod, 0);
        run(3);
        stopPcMod(mod);
    }
    CHECK_EQUAL(problem, "");
}

TEST(refusesFilesThatAreNoMods) {
    begin();
    std::string problem;
    const auto refused = [&problem](std::vector<uint8_t> file) {
        const int32_t mod = startEngine({file.data(), static_cast<int32_t>(file.size())}, problem);
        CHECK_EQUAL(mod, noPcMod);
        CHECK(!problem.empty());
    };
    const std::vector<uint8_t> whole(std::begin(engine), std::end(engine));
    refused({});
    refused({'M', 'Z'});
    refused(std::vector<uint8_t>(5000, 0));
    /* Cut off at any place. */
    for (size_t size = 0; size < whole.size() - 512; size += 97) {
        refused(std::vector<uint8_t>(whole.begin(), whole.begin() + static_cast<long>(size)));
    }
    /* Damaged headers may start or not, but do not write outside. */
    for (size_t place = 0; place < 1024; place += 3) {
        std::vector<uint8_t> broken = whole;
        broken[place] ^= 0xff;
        const int32_t mod = startEngine({broken.data(), static_cast<int32_t>(broken.size())}, problem);
        if (mod != noPcMod) {
            stopPcMod(mod);
        }
    }
    CHECK_EQUAL(startEngine(engine, problem), 0);
    stopPcMod(0);
}

TEST(needsRoomForMods) {
    test::start();
    std::string problem;
    CHECK(pcModSupport() == PcModSupport::HiddenCode);
    CHECK_EQUAL(startEngine(engine, problem), noPcMod);
    CHECK_EQUAL(problem, "There is no room for mods");
    test::game.host.mods.isPossible = true;
    CHECK(pcModSupport() == PcModSupport::NoRoom);
}
