#include "online/join.hpp"

#include "online/chat.hpp"
#include "online/servers.hpp"

using namespace ol;

namespace lan {

char playerName[XL_NAME];
bool comesBack;

namespace {

constexpr int32_t mostTries = 20;
constexpr uint32_t betweenTries = 150;   /* ticks, so 5 seconds */
constexpr uint32_t patienceForOne = 900; /* more than the loader needs to find out that nobody answers */

Place last;   /* the one that let the player in */
Place target; /* the one that they want into */
bool isGuest; /* in the last one, and it is still open */
bool isKept;  /* the target goes to the servers of the user */
bool isCoded; /* the target came from a friend code */
int32_t triesLeft;
uint32_t nextTry; /* tick */
bool hasLookedForInvite;

void start() {
    xl_address to = {};
    if (readAddress(target.address, to)) {
        nextTry = tickNumber() + patienceForOne;
        online::join(to, target.password, ownName());
    }
}

void askForPassword(const char *note) {
    const bool isOpen = typeText("Password of this game", "", [](const char *typed) {
        Place friendly; /* somebody in the same house may type the code */
        const bool isCode = readPlace(typed, friendly) && friendly.password[0] != '\0';
        copyText(target.password, isCode ? friendly.password : typed);
        start();
    });
    if (!isOpen) {
        showHelp(note);
    }
}

/* The program that sent this file may have put a game into it. */
void takeInvite() {
    online::Invite invite;
    hasLookedForInvite = true;
    if (!online::invite(invite)) {
        return;
    }
    target = {};
    copyText(target.address, invite.address);
    copyText(target.password, invite.password);
    isKept = true;
    isCoded = false;
    triesLeft = mostTries;
    addLine("", 0, "Joining your server...");
    start();
}

} // namespace

/* --- Addresses --- */

bool readAddress(const char *text, xl_address &out) {
    constexpr int32_t parts = 4;
    constexpr int32_t highest = 255;
    constexpr int32_t highestPort = 65535;
    const auto number = [&text](int32_t most, int32_t &result) {
        result = 0;
        int32_t digits = 0;
        for (; *text >= '0' && *text <= '9' && result <= most; text++) {
            result = (result * 10) + (*text - '0');
            digits++;
        }
        return digits > 0 && result <= most;
    };
    out.port = XL_PORT;
    for (int32_t i = 0; i < parts; i++) {
        int32_t part = 0;
        if (!number(highest, part) || (i < parts - 1 && *text++ != '.')) {
            return false;
        }
        out.ip[i] = static_cast<uint8_t>(part);
    }
    if (*text == ':') {
        text++;
        int32_t port = 0;
        if (!number(highestPort, port) || port == 0) {
            return false;
        }
        out.port = static_cast<uint16_t>(port);
    }
    return *text == '\0';
}

bool readPlace(const char *text, Place &out) {
    xl_address address = {};
    char password[XL_CODE_PASSWORD] = {};
    if (!readAddress(text, address) && xl_read_code(text, &address, password) == 0) {
        return false;
    }
    writeAddress(address, out.address);
    copyText(out.password, password);
    return true;
}

void writeAddress(const xl_address &address, char (&out)[22]) {
    TextWriter writer(out);
    for (int32_t i = 0; i < count(address.ip); i++) {
        writer.append(i == 0 ? "" : ".", int32_t{address.ip[i]});
    }
    if (address.port != XL_PORT) {
        writer.append(":", int32_t{address.port});
    }
}

bool isSame(const xl_address &a, const xl_address &b) {
    for (int32_t i = 0; i < count(a.ip); i++) {
        if (a.ip[i] != b.ip[i]) {
            return false;
        }
    }
    return a.port == b.port;
}

/* --- In and out --- */

const char *ownName() {
    if (playerName[0] == '\0') {
        constexpr int32_t first = 100;
        constexpr int32_t many = 900;
        TextWriter(playerName).append("Player ", first + randomBelow(many));
    }
    return playerName;
}

bool canStart() {
    const online::Status &status = online::status();
    if (status.state == online::State::NoLoader) {
        showHelp("The loader does not answer. Start the menu again.");
        return false;
    }
    const bool isIn = status.state == online::State::Joined || status.state == online::State::Joining;
    if (isIn && !isComingBack()) {
        showHelp("You are in a game already. Leave it first.");
        return false;
    }
    return true;
}

void join(const Place &place, bool needsPassword) {
    if (!canStart()) {
        return;
    }
    stopComingBack();
    target = place;
    isKept = false;
    isCoded = false;
    if (needsPassword && target.password[0] == '\0') {
        askForPassword("This game needs a password.");
    } else {
        start();
    }
}

void joinLast() {
    if (last.address[0] == '\0') {
        showHelp("You have not joined a game yet.");
    } else {
        join(Place(last));
    }
}

namespace {

void joinText(const char *text, const char *whenWrong) {
    Place place;
    if (*text == '\0') {
        return;
    }
    if (!readPlace(text, place)) {
        showHelp(whenWrong);
        return;
    }
    xl_address to = {};
    const bool hasPassword = place.password[0] != '\0';
    if (const Place *const known = readAddress(place.address, to) ? findServer(to) : nullptr; known && !hasPassword) {
        place = *known;
    }
    if (canStart()) {
        join(place);
        isKept = true;
        isCoded = !readAddress(text, to);
    }
}

} // namespace

void joinTyped() {
    typeText("Address of the host, like 192.168.0.5", last.address,
             [](const char *text) { joinText(text, "That is not an address. It looks like 192.168.0.5"); });
}

void joinWithCode() {
    typeText("Friend code", "",
             [](const char *text) { joinText(text, "Something in that code is mistyped. Check each letter."); });
}

bool isByCode() {
    return isCoded;
}

void leave() {
    const online::State state = online::status().state;
    const bool wasComing = isComingBack();
    stopComingBack();
    if (state == online::State::Joined || state == online::State::Joining) {
        online::leave();
    } else {
        showHelp(wasComing ? "It does not try again any more." : "You are not in a game.");
    }
}

bool isComingBack() {
    return triesLeft > 0;
}

void stopComingBack() {
    triesLeft = 0;
}

void arrive(const online::Status &status) {
    stopComingBack();
    isGuest = !status.isHost && target.address[0] != '\0';
    if (!isGuest) {
        return;
    }
    copyText(target.name, status.game);
    last = target;
    if (isKept) {
        keepServer(last);
        isKept = false;
    }
    if (last.admin[0] != '\0') {
        online::command(XL_COMMAND_LOGIN, -1, 0, last.admin);
    }
}

void keepAdminPassword(const char *password) {
    if (isGuest) {
        copyText(last.admin, password);
        keepServerAdmin(last);
    }
}

void goOut(const online::Status &status) {
    const bool isBroken = status.reason == XL_LOST && comesBack && isGuest;
    isGuest = false;
    if (isComingBack()) {
        const bool isWorthIt = status.reason == XL_NO_ANSWER || status.reason == XL_LOST || status.reason == XL_FULL;
        triesLeft = isWorthIt ? triesLeft - 1 : 0;
        if (isWorthIt && triesLeft == 0) {
            addLine("", 0, "Nobody answers any more. Join again when the game is back.");
        }
    } else if (isBroken) {
        target = last;
        triesLeft = mostTries;
        addLine("", 0, "Joining again by itself...");
    }
    nextTry = tickNumber() + betweenTries;
    if (status.reason == XL_WRONG_PASSWORD) {
        askForPassword("The password is wrong.");
    }
}

void updateJoining(const online::Status &status) {
    if (status.state != online::State::Offline) {
        return;
    }
    if (!hasLookedForInvite) {
        takeInvite();
    } else if (isComingBack() && static_cast<int32_t>(tickNumber() - nextTry) >= 0) {
        start();
    }
}

void forgetJoining() {
    stopComingBack();
    target = {};
    isGuest = false;
    isKept = false;
    isCoded = false;
    hasLookedForInvite = false;
}

} // namespace lan

namespace {

constexpr Setting settings[] = {
    {"online_name", lan::playerName},     {"online_address", lan::last.address},
    {"online_last_name", lan::last.name}, {"online_last_pass", lan::last.password},
    {"online_last_adm", lan::last.admin}, {"online_come_back", lan::comesBack, true},
};

} // namespace

const Feature joinFeature = {.settings = settings};
