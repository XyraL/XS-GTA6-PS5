#include "ol_loader/online.hpp"

#include <algorithm>
#include <array>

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

} // namespace ol::loader
