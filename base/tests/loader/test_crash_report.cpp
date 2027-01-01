#include "check.hpp"

#include "ol_loader/crash_report.hpp"

#include <string>
#include <vector>

using namespace ol::loader;

namespace {

/* As the console writes it. */
std::string report(int process, const std::string &address) {
    return "<118>[SceShellCore] something else\n"
           "#\n"
           "# A user thread receives a fatal signal\n"
           "#\n"
           "# signal: 11 (SIGSEGV)\n"
           "# thread ID: 101752\n"
           "# proc ID: " +
           std::to_string(process) +
           "\n"
           "# proc name: eboot.bin\n"
           "# reason: page fault (user read data, page not present)\n"
           "<118>[SceShellCore] in the middle of it\n"
           "# registers:\r\n"
           "# rip: " +
           address +
           "  eflags: 00010246\n"
           "# backtrace:\n"
           "# 00000000004f3e08\n"
           "# dynamic libraries:\n"
           "# /app0/eboot.bin\n";
}

} // namespace

TEST(findsTheCrashOfTheGame) {
    const std::vector<std::string> lines = findCrash(report(164, "0000000001234567"), 164);
    CHECK_EQUAL(lines.size(), size_t{10});
    if (lines.size() != 10) {
        return;
    }
    CHECK_EQUAL(lines.front().c_str(), "A user thread receives a fatal signal");
    CHECK_EQUAL(lines[5].c_str(), "reason: page fault (user read data, page not present)");
    CHECK_EQUAL(lines[6].c_str(), "registers:");
    CHECK_EQUAL(lines[7].c_str(), "rip: 0000000001234567  eflags: 00010246");
    CHECK_EQUAL(lines.back().c_str(), "00000000004f3e08");
}

TEST(takesTheLastCrashAndNoneOfAnotherProcess) {
    const std::string two = report(164, "0000000000000001") + report(164, "0000000000000002");
    CHECK_EQUAL(findCrash(two, 164)[7].c_str(), "rip: 0000000000000002  eflags: 00010246");
    CHECK(findCrash(two, 165).empty());
    CHECK(findCrash("", 164).empty());
    CHECK(findCrash("<118>[SceShellCore] KillApp\n# rip: 1\n", 164).empty());
}

/* One that was cut off, or never ends. */
TEST(keepsWhatIsThereOfACrash) {
    const std::string whole = report(164, "0000000000000001");
    CHECK_EQUAL(findCrash(whole.substr(0, whole.find("# registers")), 164).size(), size_t{6});
    std::string endless = whole.substr(0, whole.find("# dynamic"));
    for (int i = 0; i < 500; i++) {
        endless += "# 00000000004f3e08\n";
    }
    CHECK_EQUAL(findCrash(endless, 164).size(), size_t{80});
    /* One that the graphics chip caused has no thread. */
    CHECK_EQUAL(findCrash("# exception: 0xa0024301 (SYSTEM)\n# of the system\n", 164).size(), size_t{2});
}
