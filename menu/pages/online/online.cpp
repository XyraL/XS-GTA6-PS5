#include "online/online.hpp"

#include "about/about.hpp"
#include "common/fixed_list.hpp"
#include "common/map_mark.hpp"
#include "common/screen_box.hpp"
#include "online/admin.hpp"
#include "online/boarding.hpp"
#include "online/cars.hpp"
#include "online/chat.hpp"
#include "online/join.hpp"
#include "online/looks.hpp"
#include "online/me.hpp"
#include "online/players.hpp"
#include "online/rules.hpp"
#include "online/server_settings.hpp"
#include "online/servers.hpp"
#include "online/shots.hpp"
#include "online/together.hpp"
#include "online/voice.hpp"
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
char codePassword[XL_PASSWORD]; /* in the friend code, so that it stays the same the next time */
int32_t mostPlayers;
int32_t practicePlayers;
int32_t street;
bool sameWorld;

bool isJoined; /* in the last frame */
online::State stateBefore;
uint32_t endingsBefore;
online::Way wayBefore;
char codeBefore[XL_CODE];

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
        return lan::isByCode() ? "Nobody answers. Is the game open? In the same house, use Games nearby."
                               : "Nobody answers there. Is the game still open?";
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

void startHosting(bool isForAll) {
    if (!lan::canStart()) {
        return;
    }
    lan::stopComingBack();
    online::host({.game = nameOfGame(),
                  .password = isForAll && password[0] == '\0' ? codePassword : password,
                  .name = lan::ownName(),
                  .mostPlayers = mostPlayers,
                  .isPvp = lan::isPvp,
                  .isForAll = isForAll});
    online::setPracticePlayers(practicePlayers);
}

void host() {
    startHosting(false);
}

/* --- Friends from anywhere --- */

void hostForAll() {
    const online::Status &status = online::status();
    if (status.state != online::State::Joined || !status.isHost) {
        startHosting(true);
    } else if (status.way == online::Way::Open) {
        char text[XL_CODE + 32];
        TextWriter(text).append("Your friend code is ", status.code);
        showHelp(text);
    } else {
        online::openWay(); /* the game is open at home already */
    }
}

void writeCode(TextWriter &out) {
    const online::Status &status = online::status();
    switch (status.way) {
    case online::Way::None:
        out.append("-");
        break;
    case online::Way::Asking:
        out.append("Asking your router...");
        break;
    case online::Way::Open:
        out.append(status.code);
        break;
    case online::Way::Refused:
        out.append("Your router said no");
        break;
    case online::Way::Shared:
        out.append("Friends can not reach you");
        break;
    default:
        out.append("No answer from your router");
        break;
    }
}

/* Also when the home gets another address while they play. */
void tellWay(const online::Status &status) {
    const bool isOther = status.way != wayBefore || !sameText(status.code, codeBefore);
    if (!isOther) {
        return;
    }
    wayBefore = status.way;
    copyText(codeBefore, status.code);
    char text[XL_CODE + 32];
    switch (status.way) {
    case online::Way::Open:
        TextWriter(text).append("Your friend code is ", status.code);
        lan::addLine("", 0, text);
        if (status.madePassword[0] != '\0') {
            copyText(codePassword, status.madePassword);
        }
        break;
    case online::Way::Shared:
        lan::addLine("", 0, "Your internet provider gives you no address of your own, so friends can not reach you.");
        lan::addLine("", 0, "Let one of them host, or use a server.");
        break;
    case online::Way::NoNetwork:
        lan::addLine("", 0, "This console has no network.");
        break;
    case online::Way::NoAnswer:
    case online::Way::Refused:
        lan::addLine("", 0,
                     status.way == online::Way::Refused ? "Your router does not let friends in."
                                                        : "Your router does not answer.");
        lan::addLine("", 0, "Turn on UPnP in its settings, then pick Host for friends anywhere again.");
        break;
    default:
        break;
    }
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
        .about("You do not hear them or see what they write"),
};

/* With what an admin can do, for the one who is open. */
FixedList<Item, 24> chosenRows;

void openPlayer(const Page &page) {
    chosen = static_cast<int32_t>(&page - playerPages);
    isChosenMuted = lan::isMuted(chosen);
    lan::openManaged(chosen);
    chosenRows.clear();
    for (const Item &item : playerItems) {
        chosenRows.add(item);
    }
    lan::openRole(chosen);
    for (const Item &item : lan::roleItems()) {
        chosenRows.add(item);
    }
    for (const Item &item : lan::manageItems()) {
        chosenRows.add(item);
    }
    playerPages[chosen].items = chosenRows;
}

void openPlayers(const Page & /*page*/) {
    const online::View &view = online::view();
    int32_t rows = 0;
    for (int32_t i = 0; i < count(playerPages); i++) {
        if (!view.players[i].isHere) {
            continue;
        }
        playerPages[i] = {.title = lan::nameOfPlayer(i), .items = playerItems, .opened = openPlayer};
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
    Action("Your name", [] { typeName<lan::playerName>("Your name"); }).about("What the others see above your head"),
    Info("Now", [](TextWriter &out) { out.append(lan::playerName[0] != '\0' ? lan::playerName : "Picked for you"); }),
    Action("Name of your game", [] { typeName<gameName>("Name of your game"); })
        .about("What others find when they search"),
    Info("Now", [](TextWriter &out) { out.append(nameOfGame()); }),
    Action("Password",
           [] { typeText("Password, empty for none", password, [](const char *text) { copyText(password, text); }); })
        .about("Others need it to join your game. Leave it empty for none"),
    Info("Now", [](TextWriter &out) { out.append(password[0] != '\0' ? "Set" : "None"); }),
    Action("New friend code",
           [] {
               codePassword[0] = '\0';
               showHelp("You get a new one the next time you host. The old one does not work then.");
           })
        .about("It stays the same otherwise, so friends can come back with it"),
};

const Page namesPage = {.title = "Name and password", .items = namesItems};

constexpr Item viewItems[] = {
    Toggle("Names above heads", lan::showsNames).needs(needs<screenBoxNeeds>),
    Toggle("Players on the map", lan::showsMarks).needs(needs<mapMarkNeeds>),
    Toggle("Trails of bullets", lan::showsTrails)
        .needs(needs<lan::trailNeeds>)
        .about("A short line of light shows where the others shoot"),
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

void changePractice() {
    if (online::status().isHost) {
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
    Info("Your friend code", writeCode),
    Section("Friends anywhere"),
    Action("Join with a friend code", lan::joinWithCode)
        .icon(icons::plus)
        .needs(needs<lan::puppetNeeds>)
        .about("From the one who hosts, wherever they live"),
    Action("Host for friends anywhere", hostForAll)
        .icon(icons::screen)
        .needs(needs<lan::puppetNeeds>)
        .about("Your router lets them in, and you get a code for them. It has your internet address in it"),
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
        .needs(needs<lan::puppetNeeds>)
        .about("For a server that is not in your list. It is kept there then"),
    Action("Host a game", host)
        .icon(icons::screen)
        .needs(needs<lan::puppetNeeds>)
        .about("On this console. Others in your network can join you"),
    Action("Leave", lan::leave).icon(icons::cross),
    Section("Together"),
    Action("Write a message", lan::writeChat).about("Everybody in the game sees it"),
    Submenu("Voice chat", lan::voicePage).icon(icons::people).about("Talk with those who are near, or on the radio"),
    Submenu("Players", playersPage).icon(icons::person).about("Go to them, ride along or mute them"),
    Submenu("Meeting place", lan::meetingPage).icon(icons::pin).about("Show everybody where to meet"),
    Submenu("Roleplay", lan::rolePage).icon(icons::people).about("Your job beside your name, hands up and handcuffs"),
    Section("The game"),
    Submenu("Server settings", lan::serverSettingsPage)
        .icon(icons::toolbox)
        .about("Roleplay, world and fun for everybody. The host and the admins can change them"),
    Submenu("Admin", lan::adminPage).icon(icons::starWrench).about("Log in, announce, bring, hold and heal"),
    Number("Most players", mostPlayers, mostRange).about("For the next game that you host"),
    Number("Practice players", practicePlayers, practiceRange)
        .onChange(changePractice)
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

bool startsWith(const char *text, const char *start) {
    for (; *start != '\0'; text++, start++) {
        if (*text != *start) {
            return false;
        }
    }
    return true;
}

/* The host sends "/me waves" as "* Anna waves" and from nobody, and it belongs above Anna too. */
void rememberAction(const char *text) {
    const online::View &view = online::view();
    if (text[0] != '*' || text[1] != ' ') {
        return;
    }
    for (int32_t i = 0; i < count(view.players); i++) {
        const char *const name = lan::nameOfPlayer(i);
        const int32_t length = textLength(name);
        if (view.players[i].isHere && length > 0 && startsWith(text + 2, name) && text[2 + length] == ' ') {
            lan::rememberSaid(i, text + 3 + length);
            return;
        }
    }
}

/* What the chat shows. Returns false for anything else. */
bool tellChat(const xl_event &event) {
    char text[XL_NAME + 32];
    switch (event.kind) {
    case XL_EVENT_JOINED:
        lan::meetNewPlayer(event.player);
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
            rememberAction(event.text);
        } else if (event.player == online::status().me) {
            lan::addLine(lan::playerName, lan::colorOfPlayer(event.player), event.text);
        } else if (!lan::isMuted(event.player)) {
            lan::addLine(lan::nameOfPlayer(event.player), lan::colorOfPlayer(event.player), event.text);
            lan::rememberSaid(event.player, event.text);
        }
        return true;
    default:
        return false;
    }
}

void tell(const xl_event &event, const Player &player) {
    if (tellChat(event) || lan::takeTogether(player, event)) {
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
    } else if (event.kind == XL_EVENT_ORDER) {
        lan::followOrder(player, event);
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
    wayBefore = online::Way::None;
    codeBefore[0] = '\0';
    lan::forgetJoining();
    lan::forgetPlayers();
    lan::forgetShots();
    lan::forgetTogether();
    lan::cars.forget();
    lan::forgetBoarding();
    lan::forgetLook();
    lan::clearChat();
    lan::letGo();
    lan::forgetRules();
}

void begin() {
    lan::forgetBoarding();
    lan::forgetLook();
    lan::clearChat();
    lan::addLine("", 0, online::status().isHost ? "Your game is open." : "You are in the game.");
    lan::meetNewPlayer(-1);
    if (online::status().isHost) {
        lan::sendServerSettings();
        lan::sendAdminPassword();
    }
}

void end() {
    tellOnlyChat();
    lan::stopPlayers();
    lan::forgetShots();
    lan::forgetTogether();
    lan::cars.stop();
    lan::keepOwnWorld();
    lan::letGo();
    lan::forgetRules();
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
    tellWay(status);
    stateBefore = status.state;
    endingsBefore = status.endings;
    isJoined = isNow;
    if (isNow && player) {
        while (online::nextEvent(event)) {
            tell(event, player);
        }
        lan::cars.update(player);
        lan::updateBoarding(player);
        lan::clearSeat(player);
        lan::tellState(player);
        lan::tellLook(player);
        lan::updatePlayers(player);
        lan::updateShots(player);
        lan::updateTogether(player);
        lan::shareWorld(sameWorld);
        lan::stayHeld(player);
        lan::followRules(player, streets::percents[street]);
        lan::updateAdmin();
    }
    lan::updateServerSettings();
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
            lan::forgetBoarding();
            lan::forgetLook();
        },
};

constexpr Setting settings[] = {
    {"online_game", gameName},
    {"online_password", password},
    {"online_code", codePassword},
    {"online_most", mostPlayers, mostRange},
    {"online_practice", practicePlayers, practiceRange},
    {"online_names", lan::showsNames, true},
    {"online_marks", lan::showsMarks, true},
    {"online_trails", lan::showsTrails, true},
    {"online_same_world", sameWorld, true},
    {"online_streets", street, streets::names, streets::empty},
    {"online_job", lan::job, lan::jobNames, XL_JOB_NONE},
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
