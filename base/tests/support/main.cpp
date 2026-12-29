#include "check.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

int failures;

/* Made on first use, as the tests of other files are added before main starts. */
std::vector<void (*)()> &tests() {
    static std::vector<void (*)()> all;
    return all;
}

} // namespace

bool check::add(void (*test)()) {
    tests().push_back(test);
    return true;
}

void check::fail(const char *file, int line, const std::string &message) {
    std::cout << file << ':' << line << ": " << message << '\n';
    failures++;
}

/* With two numbers it runs one part of the tests: "menu 0 4" to "menu 3 4" can run at the same time. */
int main(int count, char **arguments) {
    constexpr int decimal = 10;
    const bool isPart = count == 3;
    const size_t part = isPart ? std::strtoul(arguments[1], nullptr, decimal) : 0;
    const size_t parts = isPart ? std::strtoul(arguments[2], nullptr, decimal) : 1;
    size_t passed = 0;
    for (size_t i = part; i < tests().size(); i += parts) {
        tests()[i]();
        passed++;
    }
    if (failures != 0) {
        std::cout << arguments[0] << ": " << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << arguments[0] << ": " << passed << " tests passed\n";
    return 0;
}
