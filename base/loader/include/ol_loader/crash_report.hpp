#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <sys/types.h>

namespace ol::loader {

/* What the console wrote in its own log about the crash of a process: the reason, the registers and the way there.
 * Nothing when that process did not crash. Other programs write into the middle of it, so their lines are left out. */
std::vector<std::string> findCrash(std::string_view consoleLog, pid_t process);

/* Copies it to loader.log, as the game is gone by then. What the console has written since its log was last read is
 * still there, unless another program reads it all the time. */
void logCrash(pid_t process, const char *consoleLog = "/dev/klog");

} // namespace ol::loader
