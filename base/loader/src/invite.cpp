#include "ol_loader/online.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace ol::loader {

namespace {

/*
 * The PC program of LINK finds the first 16 letters in the file that it sends, and writes an address and a password
 * behind them. So the player is in the game right away, without typing anything on the console.
 */
constexpr size_t markSize = 16;
constexpr size_t addressSize = sizeof online::Invite::address;
constexpr size_t passwordSize = sizeof online::Invite::password;

__attribute__((used)) volatile char card[markSize + addressSize + passwordSize + 2] = "XS-LINK-INVITE-1";

template <size_t size> void copyFrom(size_t place, char (&out)[size]) {
    for (size_t i = 0; i < size - 1; i++) {
        out[i] = card[place + i];
    }
    out[size - 1] = '\0';
}

} // namespace

online::Invite inviteInFile() {
    online::Invite invite;
    copyFrom(markSize, invite.address);
    copyFrom(markSize + addressSize, invite.password);
    return invite;
}

/* This text is not in here a second time, or the program could take the wrong place. */
void giveInviteTo(std::string &file) {
    const std::string mine(const_cast<const char *>(card),
                           sizeof card); // NOLINT(cppcoreguidelines-pro-type-const-cast)
    const size_t place = file.find(mine.substr(0, markSize));
    if (mine[markSize] != '\0' && place != std::string::npos && place + mine.size() <= file.size()) {
        file.replace(place, mine.size(), mine);
    }
}

} // namespace ol::loader
