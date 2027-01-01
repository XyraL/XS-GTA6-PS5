#include "online/online.hpp"

#include "about/about.hpp"
#include "common/map_mark.hpp"
#include "common/screen_box.hpp"
#include "online/cars.hpp"
#include "online/chat.hpp"
#include "online/join.hpp"
#include "online/looks.hpp"
#include "online/me.hpp"
#include "online/players.hpp"
#include "online/servers.hpp"
#include "world/density.hpp"

using namespace ol;

namespace {

constexpr IntRange mostRange = {.min = 2, .max = XL_MOST_PLAYERS, .step = 1, .initial = XL_MOST_PLAYERS};
constexpr IntRange practiceRange = {.min = 0, .max = 15, .step = 1, .initial = 0};

namespace streets {

constexpr int32_t empty = 0;
constexpr const char *names[] = {"None", "A few", "As usual", nullptr};
constexpr int32_t percents[] = {0, 20, noStreetLimit};
static_assert(count(names) == count(percents) + 1, "a limit for each name");

} // namespace streets

char gameName[XL_NAME];
char password[XL_PASSWORD];
bool isPvp;
int32_t mostPlayers;
int32_t practicePlayers;
int32_t street;
bool sameWorld;

bool isJoined; /* in the last frame */
online::State stateBefore;
uint32_t endingsBefore;

/* --- Starting and ending --- */

const char *nameOfGame() {
    static char usual[XL_NAME];
    if (gameName[0] != '\0') {
        return gameName;
    }
    char owner[XL_NAME - 7];
    copyText(owner, lan::ownName());
    TextWriter(usual).append(owner, "'s game");
    return usual;
}

const char *textOf(xl_reason reason) {
    switch (reason) {
    case XL_LEFT:
        return "You left the game.";
    case XL_NO_ANSWER:
        return "Nobody answers there. Is the game still open?";
    case XL_LOST:
        return "The connection is lost.";
    case XL_FULL:
        return "The game is full.";
    case XL_WRONG_PASSWORD:
        return "The password is wrong.";
    case XL_OTHER_VERSION:
        return "They have another version of LINK. Both need the same one.";
    case XL_KICKED:
        return "The host has removed you.";
    case XL_CLOSED:
        return "The host has ended the game.";
    default:
        return "";
    }
}

void host() {
    if (!lan::canStart()) {
        return;
    }
    lan::stopComingBack();
    online::host({.game = nameOfGame(),
                  .password = password,
                  .name = lan::ownName(),
                  .mostPlayers = mostPlayers,
                  .isPvp = isPvp});
    online::setPracticePlayers(practicePlayers);
}

/* --- Players --- */

int32_t chosen; /* whose page is open */
bool isChosenMuted;
Page playerPages[XL_MOST_PLAYERS];
Item playerRows[XL_MOST_PLAYERS + 1];

void openPlayers(const Page &page);

Page playersPage = {.title = "Players", .opened = openPlayers};

void writePlayer(TextWriter &out) {
    const online::PlayerNow &now = online::view().players[chosen];
    if (!now.isHere) {
        out.append("Has left");
        return;
    }
    out.append(lan::menuOfPlayer(chosen), ", ", now.ping, " ms");
}

void writeDistance(TextWriter &out) {
    const online::PlayerNow &now = online::view().players[chosen];
    if (now.hasState) {
        const float away = lan::vectorOf(now.state.position).distance(Player::current().position());
        out.append(static_cast<int32_t>(away), " m away");
    } else {
        out.append("Not known");
    }
}

constexpr Item playerItems[] = {
    Info("Plays with", writePlayer),
    Info("Where", writeDistance),
    Action("Go to them", [] { lan::goTo(chosen); })
        .icon(icons::pin)
        .needs(needs<Player::teleportNeeds>)
        .about("Takes you there, with your vehicle"),
    Action("Ride along", [] { lan::rideWith(chosen); })
        .icon(icons::car)
        .needs(needs<Vehicle::seatNeeds, Person::enterNeeds>)
        .about("Takes a free seat in the vehicle they are in"),
    Toggle("Mute", isChosenMuted)
        .onChange([] { lan::mute(chosen, isChosenMuted); })
        .about("You do not see what they write"),
    Action("Remove from the game",
           [] {
               if (online::status().isHost) {
                   online::kick(chosen);
               } else {
                   showHelp("Only the host can do that.");
               }
           })
        .icon(icons::cross)
        .about("Only for the host"),
};

void openPlayer(const Page &page) {
    chosen = static_cast<int32_t>(&page - playerPages);
    isChosenMuted = lan::isMuted(chosen);
}

void openPlayers(const Page & /*page*/) {
    const online::View &view = online::view();
    int32_t rows = 0;
    for (int32_t i = 0; i < count(playerPages); i++) {
        if (!view.players[i].isHere) {
            continue;
        }
        playerPages[i] = {
            .title = lan::nameOfPlayer(i), .items = playerItems, .opened = openPlayer, .hasFixedRows = true};
        playerRows[rows++] = Submenu(lan::nameOfPlayer(i), playerPages[i]).icon(icons::person);
    }
    if (rows == 0) {
        playerRows[rows++] = Section("Nobody else is here");
    }
    playersPage.items = {playerRows, rows};
}

/* --- Options --- */

template <char (&text)[XL_NAME]> void typeName(const char *title) {
    typeText(title, text, [](const char *typed) { copyText(text, typed); });
}

constexpr Item namesItems[] = {
    Action("Your name", [] { typeName<lan::playerName>("Your name"); })
        .needs(needs<typingNeeds>)
        .about("What the others see above your head"),
    Info("Now", [](TextWriter &out) { out.append(lan::playerName[0] != '\0' ? lan::playerName : "Picked for you"); }),
    Action("Name of your game", [] { typeName<gameName>("Name of your game"); })
        .needs(needs<typingNeeds>)
        .about("What others find when they search"),
    Info("Now", [](TextWriter &out) { out.append(nameOfGame()); }),
    Action("Password",
           [] { typeText("Password, empty for none", password, [](const char *text) { copyText(password, text); }); })
        .needs(needs<typingNeeds>)
        .about("Others need it to join your game. Leave it empty for none"),
    Info("Now", [](TextWriter &out) { out.append(password[0] != '\0' ? "Set" : "None"); }),
};

const Page namesPage = {.title = "Name and password", .items = namesItems};

constexpr Item viewItems[] = {
    Toggle("Names above heads", lan::showsNames).needs(needs<screenBoxNeeds>),
    Toggle("Players on the map", lan::showsMarks).needs(needs<mapMarkNeeds>),
    Toggle("Same time and weather", sameWorld)
        .needs(needs<World::timeNeeds>)
        .about("As in the game of the player who came first"),
    Choice("Traffic and people", street, streets::names)
        .needs(needs<trafficDensityNeeds, peopleDensityNeeds>)
        .about("They are not the same for everybody, so fewer fit better"),
    Number("Players shown", lan::mostShown, lan::shownRange)
        .about("Only the nearest ones are there; the others are on the map"),
    Number("Jason and Lucia at once", lan::mostStory, lan::storyRange)
        .about("More look like somebody else, as too many of them can crash the game"),
};

const Page viewPage = {.title = "What you see", .items = viewItems};

void changeRules() {
    if (online::status().isHost) {
        online::setPvp(isPvp);
        online::setPracticePlayers(practicePlayers);
    }
}

/* --- The page --- */

/* With this one. */
int32_t countPlayers() {
    int32_t players = 1;
    for (const online::PlayerNow &player : online::view().players) {
        players += player.isHere ? 1 : 0;
    }
    return players;
}

void writeStatus(TextWriter &out) {
    const online::Status &status = online::status();
    switch (status.state) {
    case online::State::NoLoader:
        out.append("Not ready");
        break;
    case online::State::Joining:
        out.append("Joining...");
        break;
    case online::State::Joined: {
        const int32_t players = countPlayers();
        out.append(status.game, ", ", players, players == 1 ? " player" : " players");
        break;
    }
    default:
        out.append(lan::isComingBack() ? "Joining again..." : "Not in a game");
        break;
    }
}

void writeAddress(TextWriter &out) {
    const online::Status &status = online::status();
    if (status.problem[0] != '\0') {
        out.append(status.problem);
    } else {
        out.append(status.address[0] != '\0' ? status.address : "-");
    }
}

constexpr Item items[] = {
    Info("Now", writeStatus),
    Info("Address of the host", writeAddress),
    Section("Play"),
    Action("Join the last game again", lan::joinLast)
        .icon(icons::person)
        .needs(needs<lan::puppetNeeds>)
        .about("The one that you joined before, with its password"),
    Submenu("My servers", lan::serversPage)
        .icon(icons::laptop)
        .about("Those you play on, and whether somebody is there"),
    Submenu("Games nearby", lan::gamesPage).icon(icons::pin).about("Finds the games in your network"),
    Action("Join by address", lan::joinTyped)
        .icon(icons::plus)
        .needs(needs<typingNeeds, lan::puppetNeeds>)
        .about("For a server that is not in your list. It is kept there then"),
    Action("Host a game", host)
        .icon(icons::screen)
        .needs(needs<lan::puppetNeeds>)
        .about("On this console. Others in your network can join you"),
    Action("Leave", lan::leave).icon(icons::cross),
    Section("Together"),
    Action("Write a message", lan::writeChat).needs(needs<typingNeeds>).about("Everybody in the game sees it"),
    Submenu("Players", playersPage).icon(icons::person).about("Go to them, ride along, mute or remove"),
    Section("Your game"),
    Toggle("Players can hurt each other", isPvp).onChange(changeRules).about("The host decides this for everybody"),
    Number("Most players", mostPlayers, mostRange).about("For the next game that you host"),
    Number("Practice players", practicePlayers, practiceRange)
        .onChange(changeRules)
        .about("They do what you did some seconds ago, so you can try it alone"),
    Section("Options"),
    Toggle("Come back by itself", lan::comesBack).about("Joins again when the connection breaks, for some minutes"),
    Submenu("Name and password", namesPage),
    Submenu("What you see", viewPage),
#ifdef OL_BESIDE_A_MENU /* LINK.elf has no other pages above this one */
    Section("This menu"),
    Submenu("Settings", linkSettingsPage).icon(icons::toolbox),
    Submenu("About", aboutPage).icon(icons::starWrench),
#endif
};

/* --- Every frame --- */

/* What the chat shows. Returns false for anything else. */
bool tellChat(const xl_event &event) {
    char text[XL_NAME + 32];
    switch (event.kind) {
    case XL_EVENT_JOINED:
        TextWriter(text).append(event.text, " is here");
        lan::addLine("", 0, text);
        return true;
    case XL_EVENT_LEFT:
        TextWriter(text).append(event.text, event.number == XL_KICKED ? " was removed" : " has left");
        lan::addLine("", 0, text);
        return true;
    case XL_EVENT_CHAT:
        if (event.player == XL_NOBODY) {
            lan::addLine("", 0, event.text);
        } else if (event.player == online::status().me) {
            lan::addLine(lan::playerName, lan::colorOfPlayer(event.player), event.text);
        } else if (!lan::isMuted(event.player)) {
            lan::addLine(lan::nameOfPlayer(event.player), lan::colorOfPlayer(event.player), event.text);
        }
        return true;
    default:
        return false;
    }
}

void tell(const xl_event &event, const Player &player) {
    if (tellChat(event)) {
        return;
    }
    if (event.kind == XL_EVENT_HIT) {
        const bool wasAlive = player.isAlive();
        lan::takeHit(player, clamp<int32_t>(static_cast<int32_t>(event.number), 0, 100));
        if (wasAlive && !player.isAlive()) {
            char text[XL_NAME + 32];
            TextWriter(text).append(lan::nameOfPlayer(event.player), " got you");
            lan::addLine("", 0, text);
        }
    } else if (event.kind == XL_EVENT_ANIMATION) {
        lan::animatePlayer(event.player, event.animation);
    }
}

/* While the player is not there, such as in a loading screen, nobody can hit them. */
void tellOnlyChat() {
    static xl_event event; /* large */
    while (online::nextEvent(event)) {
        tellChat(event);
    }
}

void forgetAll() {
    isJoined = false;
    stateBefore = online::State::NoLoader;
    lan::forgetJoining();
    lan::forgetPlayers();
    lan::cars.forget();
    lan::forgetLook();
    lan::clearChat();
    streetLimit = noStreetLimit;
}

void begin() {
    lan::forgetLook();
    lan::clearChat();
    lan::addLine("", 0, online::status().isHost ? "Your game is open." : "You are in the game.");
}

void end() {
    tellOnlyChat();
    lan::stopPlayers();
    lan::cars.stop();
    lan::keepOwnWorld();
    streetLimit = noStreetLimit;
}

void frame() {
    static xl_event event; /* large */
    const online::Status &status = online::status();
    const Player player = Player::current();
    const bool isNow = status.state == online::State::Joined;
    if (isNow && !isJoined) {
        begin();
        lan::arrive(status);
    } else if (!isNow && isJoined) {
        end();
    }
    /* A short try can begin and end between two frames. */
    const bool wasIn = stateBefore == online::State::Joined || stateBefore == online::State::Joining;
    const bool isEnding = status.endings != endingsBefore && stateBefore != online::State::NoLoader;
    if (status.state == online::State::Offline && (wasIn || isEnding)) {
        if (!lan::isComingBack()) {
            lan::addLine("", 0, status.problem[0] != '\0' ? status.problem : textOf(status.reason));
        }
        lan::goOut(status);
    }
    lan::updateJoining(status);
    stateBefore = status.state;
    endingsBefore = status.endings;
    isJoined = isNow;
    if (isNow && player) {
        while (online::nextEvent(event)) {
            tell(event, player);
        }
        lan::cars.update(player);
        lan::clearSeat(player);
        lan::tellState(player);
        lan::tellLook(player);
        lan::updatePlayers(player);
        lan::shareWorld(sameWorld);
        streetLimit = streets::percents[street];
    }
    lan::showChat();
}

void background() {
    if (isJoined && !isInPlay()) {
        lan::tellAway();
        tellOnlyChat();
    }
}

constexpr Events events = {
    .playEnded =
        [] {
            lan::forgetPlayers();
            lan::cars.forget();
            lan::forgetLook();
        },
};

constexpr Setting settings[] = {
    {"online_game", gameName},
    {"online_password", password},
    {"online_pvp", isPvp, true},
    {"online_most", mostPlayers, mostRange},
    {"online_practice", practicePlayers, practiceRange},
    {"online_names", lan::showsNames, true},
    {"online_marks", lan::showsMarks, true},
    {"online_same_world", sameWorld, true},
    {"online_streets", street, streets::names, streets::empty},
    {"online_shown", lan::mostShown, lan::shownRange},
    {"online_story", lan::mostStory, lan::storyRange},
};

} // namespace

const Page onlinePage = {
    .title = "LINK",
    .items = items,
    .note =
        [](TextWriter &out) {
            if (isJoined) {
                const int32_t players = countPlayers();
                out.append(players, players == 1 ? " player" : " players");
            }
        },
};

const Feature onlineFeature = {
    .settings = settings, .init = forgetAll, .background = background, .frame = frame, .events = &events};

void showAnimationToOthers(uint32_t file, uint32_t clip, bool isLoop) {
    if (isJoined) {
        online::animate({.file = file, .clip = clip, .is_loop = static_cast<uint8_t>(isLoop ? 1 : 0)});
    }
}
