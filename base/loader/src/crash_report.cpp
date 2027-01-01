#include "ol_loader/crash_report.hpp"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>

#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

constexpr std::string_view lastLine = "# dynamic libraries"; /* and then all of them, which are always the same */

/* A line of the console may start with its level, such as <118>. */
std::string_view withoutLevel(std::string_view line) {
    const size_t end = line.starts_with('<') ? line.find('>') : std::string_view::npos;
    return end == std::string_view::npos ? line : line.substr(end + 1);
}

bool isStart(std::string_view line) {
    return line.starts_with("# A user thread receives a fatal signal") || line.starts_with("# exception:");
}

bool isOfAnother(std::string_view line, pid_t process) {
    constexpr std::string_view label = "# proc ID: ";
    return line.starts_with(label) && std::atoi(std::string(line.substr(label.size())).c_str()) != process;
}

} // namespace

std::vector<std::string> findCrash(std::string_view consoleLog, pid_t process) {
    constexpr size_t mostLines = 80;
    std::vector<std::string> found;
    bool isInside = false;
    while (!consoleLog.empty()) {
        const size_t end = consoleLog.find('\n');
        std::string_view line = withoutLevel(consoleLog.substr(0, end));
        consoleLog.remove_prefix(end == std::string_view::npos ? consoleLog.size() : end + 1);
        while (line.ends_with('\r') || line.ends_with(' ')) {
            line.remove_suffix(1);
        }
        if (isStart(line)) {
            found.clear(); /* the last one counts */
            isInside = true;
        } else if (isInside && isOfAnother(line, process)) {
            found.clear();
            isInside = false;
        } else if (line.starts_with(lastLine) || found.size() == mostLines) {
            isInside = false;
        }
        if (isInside && line.size() > 1 && line.starts_with('#')) {
            found.emplace_back(line.substr(line.starts_with("# ") ? 2 : 1));
        }
    }
    return found;
}

void logCrash(pid_t process, const char *consoleLog) {
    constexpr size_t most = size_t{1} << 20U;
    constexpr int mostPauses = 15;
    constexpr useconds_t pause = 100'000;
    const int file = open(consoleLog, O_RDONLY | O_NONBLOCK);
    if (file < 0) {
        log("crash: the log of the console can not be read (", errno, ")");
        return;
    }
    std::string text;
    std::array<char, 0x4000> part = {};
    for (int pauses = 0; pauses < mostPauses && text.size() < most;) {
        const ssize_t got = read(file, part.data(), part.size());
        if (got > 0) {
            text.append(part.data(), static_cast<size_t>(got));
            continue;
        }
        if (got < 0 && errno != EAGAIN && errno != EINTR) {
            break;
        }
        /* The console may still write it. */
        if (const size_t start = text.rfind("# proc ID:");
            start != std::string::npos && text.find(lastLine, start) != std::string::npos) {
            break;
        }
        usleep(pause);
        pauses++;
    }
    close(file);
    const std::vector<std::string> lines = findCrash(text, process);
    log("crash: ", lines.empty() ? "the console has no report about the game" : "the console's report about the game");
    for (const std::string &line : lines) {
        log("crash: ", line);
    }
}

} // namespace ol::loader
