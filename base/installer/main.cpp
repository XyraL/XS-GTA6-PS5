#include "pack.hpp"

#include <cstdio>

#include <sys/stat.h>

#include "ol_version.hpp"

/* Puts scripts into the folder of the menu, and ends. The menu sees them by itself, also while it runs. */

namespace {

/* Filled in by base/tools/pack_scripts.py. It is volatile so that the compiler does not count on it being empty. */
[[gnu::used, gnu::aligned(16)]] volatile ol::installer::Pack pack = {
    .magic = {'O', 'L', ' ', 'S', 'C', 'R', 'I', 'P', 'T', ' ', 'P', 'A', 'C', 'K', ' ', '1'},
    .count = 0,
    .size = 1, /* so that it is in the file, and not only a place in memory */
    .text = {},
};

struct NotificationRequest {
    char unknown[45];
    char message[3075];
};

extern "C" int sceKernelSendNotificationRequest(int device, NotificationRequest *request, size_t size, int blocking);

void notify(const std::string &message) {
    static NotificationRequest request;
    std::snprintf(request.message, sizeof request.message, "%s\n%s", ol::version::menuName, message.c_str());
    sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
}

} // namespace

int main() {
    constexpr mode_t everybody = 0777;
    mkdir(ol::files::folder, everybody);
    mkdir(ol::files::scripts, everybody);
    const ol::installer::Result result =
        ol::installer::install(const_cast<const ol::installer::Pack &>(pack), ol::files::scripts);
    if (result.failed > 0 || result.names.empty()) {
        notify("The scripts could not be installed.");
        return 1;
    }
    const std::string menuPage = std::string(ol::version::menuName) + " Scripts.";
    notify(result.installed > 0 ? "Installed: " + result.names + "\nSwitch it on in " + menuPage
                                : "Already installed: " + result.names);
    return 0;
}
