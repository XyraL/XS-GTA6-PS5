#include "common/file_name.hpp"

using namespace ol;

void writeFileName(char (&out)[longestFileName + 1], const char *typed, int32_t number, const char *ending) {
    constexpr size_t longest = 48;
    char name[longest] = {};
    copyText(name, typed);
    for (char &letter : name) {
        const bool isOdd = letter == '/' || letter == '\\' || letter == ':' || letter == '*' || letter == '?' ||
                           letter == '"' || letter == '<' || letter == '>' || letter == '|';
        letter = isOdd ? '-' : letter;
    }
    name[0] = name[0] == '.' ? '-' : name[0];
    TextWriter writer(out);
    writer.append(name);
    if (number > 1) {
        writer.append(" ", number);
    }
    writer.append(ending);
}
