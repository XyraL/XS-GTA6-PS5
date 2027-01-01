#include "online/admin.hpp"

#include "common/second_press.hpp"
#include "online/join.hpp"
#include "online/rules.hpp"

using namespace ol;

namespace lan {

int32_t managed;

namespace {

constexpr int32_t everybody = -1;

char ownPassword[XL_PASSWORD]; /* for the admins in the games of this player */
char tried[XL_PASSWORD];       /* the last one that was typed, until it is known whether it worked */

/* What this admin did to them. Nobody tells it, so it starts again when they come back. */
struct Held {
    bool isFrozen = false;
    bool isSilent = false;
};
Held held[XL_MOST_PLAYERS];
bool isFrozen;
bool isSilent;
bool isMadeAdmin;

/* Returns false, with a note on the screen, for somebody who only plays here. */
bool may() {
    if (online::status().state != online::State::Joined) {
        showHelp("You are not in a game.");
        return false;
    }
    if (!isAdmin()) {
        showHelp("Only the host and the admins can do that.");
        return false;
    }
    return true;
}

void toAll(xl_command command, uint32_t number, const char *note) {
    if (may()) {
        online::command(command, everybody, number);
        showHelp(note);
    }
}

void logIn() {
    if (online::status().state != online::State::Joined) {
        showHelp("Join a game first.");
    } else if (isAdmin()) {
        showHelp(online::status().isHost ? "You are the host." : "You are an admin already.");
    } else {
        typeText("Password for admins", "", [](const char *text) {
            copyText(tried, text);
            online::command(XL_COMMAND_LOGIN, everybody, 0, text);
        });
    }
}

void announce() {
    if (may()) {
        typeText("Write to everybody's screen", "", [](const char *text) {
            if (*text != '\0') {
                online::command(XL_COMMAND_ANNOUNCE, everybody, 0, text);
            }
        });
    }
}

void liftBans() {
    static SecondPress again;
    if (may() && again.confirms("Everybody who was banned can join again. Press again to do it.")) {
        online::command(XL_COMMAND_FORGIVE);
        showHelp("Nobody is banned any more.");
    }
}

void writeLevel(TextWriter &out) {
    const online::Status &status = online::status();
    if (status.state != online::State::Joined) {
        out.append("Not in a game");
    } else {
        out.append(status.isHost ? "The host" : isAdmin() ? "An admin" : "A player");
    }
}

constexpr Item items[] = {
    Info("You are", writeLevel),
    Action("Log in as admin", logIn)
        .icon(icons::person)
        .needs(needs<typingNeeds>)
        .about("With the password for admins from the host. It is kept for this server"),
    Section("Everybody"),
    Action("Write an announcement", announce).needs(needs<typingNeeds>).about("Large, on the screen of everybody"),
    Action("Bring everybody to you", [] { toAll(XL_COMMAND_BRING, 0, "They are on their way."); }).icon(icons::pin),
    Action("Hold everybody", [] { toAll(XL_COMMAND_FREEZE, 1, "Nobody can move now."); })
        .about("They cannot move until you let them go"),
    Action("Let everybody go", [] { toAll(XL_COMMAND_FREEZE, 0, "Everybody can move again."); }),
    Action("Heal everybody", [] { toAll(XL_COMMAND_HEAL, 0, "Everybody is healthy."); }).icon(icons::heartPlain),
    Action("Lift all bans", liftBans).about("Those who were banned can join again"),
    Section("In your own games"),
    Action("Password for admins",
           [] {
               typeText("Password for admins, empty for none", ownPassword, [](const char *text) {
                   copyText(ownPassword, text);
                   if (online::status().isHost) {
                       online::setAdminPassword(ownPassword);
                   }
               });
           })
        .needs(needs<typingNeeds>)
        .about("Friends who know it can change the server settings in your games"),
    Info("Now", [](TextWriter &out) { out.append(ownPassword[0] != '\0' ? "Set" : "None"); }),
};

/* --- One player --- */

void toOne(xl_command command, uint32_t number = 0) {
    if (may()) {
        online::command(command, managed, number);
    }
}

void freeze() {
    toOne(XL_COMMAND_FREEZE, isFrozen ? 1 : 0);
    held[managed].isFrozen = isFrozen;
}

void silence() {
    toOne(XL_COMMAND_SILENCE, isSilent ? 1 : 0);
    held[managed].isSilent = isSilent;
}

void ban() {
    static SecondPress again;
    if (may() && again.confirms("They cannot come back then. Press again to ban them.", managed)) {
        online::command(XL_COMMAND_BAN, managed);
    }
}

/* The last one is only for the host. */
constexpr Item managing[] = {
    Section("Admin"),
    Action("Bring here", [] { toOne(XL_COMMAND_BRING); }).icon(icons::pin),
    Action("Heal", [] { toOne(XL_COMMAND_HEAL); }).icon(icons::heartPlain),
    Toggle("Hold still", isFrozen).onChange(freeze).about("They cannot move"),
    Toggle("Silence", isSilent).onChange(silence).about("Nobody hears them or sees what they write"),
    Action("Remove from the game", [] { toOne(XL_COMMAND_KICK); }).icon(icons::cross).about("They can join again"),
    Action("Ban", ban).icon(icons::cross).about("They cannot join again"),
    Toggle("Admin", isMadeAdmin)
        .onChange([] { toOne(XL_COMMAND_ADMIN, isMadeAdmin ? 1 : 0); })
        .about("Lets them change the server settings and look after the game, until they leave"),
};

} // namespace

const Page adminPage = {.title = "Admin", .items = items};

List<const Item> manageItems() {
    return {managing, isAdmin() ? count(managing) - (online::status().level >= XL_OWNER ? 0 : 1) : 0};
}

void openManaged(int32_t player) {
    managed = player;
    isFrozen = held[player].isFrozen;
    isSilent = held[player].isSilent;
    isMadeAdmin = online::view().players[player].level >= XL_ADMIN;
}

void sendAdminPassword() {
    if (ownPassword[0] != '\0') {
        online::setAdminPassword(ownPassword);
    }
}

void updateAdmin() {
    for (int32_t i = 0; i < count(held); i++) {
        if (!online::view().players[i].isHere) {
            held[i] = {};
        }
    }
    if (tried[0] != '\0' && isAdmin()) {
        keepAdminPassword(tried);
        tried[0] = '\0';
    }
}

} // namespace lan

namespace {

constexpr Setting settings[] = {{"online_admin", lan::ownPassword}};

} // namespace

const Feature adminFeature = {.settings = settings};
