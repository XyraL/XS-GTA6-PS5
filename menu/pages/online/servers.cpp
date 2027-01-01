#include "online/servers.hpp"

#include "common/fixed_list.hpp"
#include "common/slot_names.hpp"

using namespace ol;

namespace lan {
namespace {

constexpr int32_t mostServers = 8;

Place servers[mostServers]; /* each stays in its place, and those without an address are free */

/* They answer even when they are not in this network. */
void searchAll() {
    for (const Place &server : servers) {
        xl_address address = {};
        if (readAddress(server.address, address)) {
            online::ask(address);
        }
    }
    online::search();
}

void joinFound(const xl_game &game) {
    if (game.version != XL_VERSION) {
        showHelp("They have another version of LINK. Both need the same one.");
        return;
    }
    Place place;
    if (const Place *const known = findServer(game.address)) {
        place = *known;
    }
    writeAddress(game.address, place.address);
    join(place, game.has_password != 0);
}

/* --- Games nearby --- */

constexpr int32_t mostGames = 8;
char gameLabels[mostGames][64];

void writeGames() {
    const List<const xl_game> games = online::games();
    const bool isSearching = online::status().isSearching;
    for (int32_t i = 0; i < mostGames; i++) {
        TextWriter label(gameLabels[i]);
        if (i < games.size()) {
            const xl_game &game = games[i];
            label.append(game.name[0] != '\0' ? game.name : "Game", ", ", game.players, " of ", game.most_players);
            label.append(game.has_password != 0 ? ", password" : "");
            label.append(game.version != XL_VERSION ? ", other version" : "");
        } else if (i == games.size()) {
            label.append(isSearching ? "Searching..." : "No more games found");
        } else {
            label.append("-");
        }
    }
}

void joinGame(const Item &item) {
    const auto index = static_cast<int32_t>(&item.context<char[64]>() - gameLabels);
    const List<const xl_game> games = online::games();
    if (index < games.size()) {
        joinFound(games[index]);
    }
}

constexpr Item gameRow(int32_t index) {
    return Action(gameLabels[index], joinGame).with(&gameLabels[index]);
}

constexpr Item gamesItems[] = {
    Action("Search again", searchAll).about("Looks in your network and asks your servers, which takes three seconds"),
    Section("Games"),
    gameRow(0),
    gameRow(1),
    gameRow(2),
    gameRow(3),
    gameRow(4),
    gameRow(5),
    gameRow(6),
    gameRow(7),
};

/* --- My servers --- */

int32_t chosen; /* whose page is open */
char serverLabels[mostServers][64];
Page serverPages[mostServers];
FixedList<Item, mostServers + 4> serverRows;
bool isListOld;

const char *nameOf(const Place &server) {
    return server.name[0] != '\0' ? server.name : server.address;
}

const xl_game *answerOf(const Place &server) {
    xl_address address = {};
    if (!readAddress(server.address, address)) {
        return nullptr;
    }
    for (const xl_game &game : online::games()) {
        if (isSame(game.address, address)) {
            return &game;
        }
    }
    return nullptr;
}

void writeState(TextWriter &out, const Place &server) {
    if (server.address[0] == '\0') {
        out.append("Removed");
    } else if (const xl_game *const game = answerOf(server)) {
        out.append(game->players, " of ", game->most_players, " players");
        out.append(game->version != XL_VERSION ? ", other version" : "");
    } else {
        out.append(online::status().isSearching ? "asking..." : "no answer");
    }
}

void writeServers() {
    for (int32_t i = 0; i < mostServers; i++) {
        if (servers[i].address[0] != '\0') {
            TextWriter label(serverLabels[i]);
            label.append(nameOf(servers[i]), ": ");
            writeState(label, servers[i]);
        }
    }
}

/* Returns false when it is none, with a note on the screen. */
bool setAddress(Place &server, const char *text) {
    Place typed;
    xl_address address = {};
    if (!readPlace(text, typed) || !readAddress(typed.address, address)) {
        showHelp("That is not an address or a friend code. An address looks like 203.0.113.5");
        return false;
    }
    if (const Place *const other = findServer(address); other && other != &server) {
        showHelp("You have this server already.");
        return false;
    }
    writeAddress(address, server.address);
    if (typed.password[0] != '\0') {
        copyText(server.password, typed.password);
    }
    isListOld = true;
    searchAll();
    return true;
}

/* False, with a note on the screen, after it was removed. */
bool isThere() {
    if (servers[chosen].address[0] == '\0') {
        showHelp("You have removed this server.");
        return false;
    }
    return true;
}

void joinServer() {
    if (isThere()) {
        const xl_game *const game = answerOf(servers[chosen]);
        join(Place(servers[chosen]), game && game->has_password != 0);
    }
}

void changeName() {
    if (isThere()) {
        typeText("Name of this server", servers[chosen].name, [](const char *text) {
            copyText(servers[chosen].name, text);
            isListOld = true;
        });
    }
}

void changeAddress() {
    if (isThere()) {
        typeText("Address, like 203.0.113.5", servers[chosen].address,
                 [](const char *text) { setAddress(servers[chosen], text); });
    }
}

void changePassword() {
    if (isThere()) {
        typeText("Password, empty for none", servers[chosen].password,
                 [](const char *text) { copyText(servers[chosen].password, text); });
    }
}

void changeAdminPassword() {
    if (isThere()) {
        typeText("Password for admins, empty for none", servers[chosen].admin,
                 [](const char *text) { copyText(servers[chosen].admin, text); });
    }
}

void removeServer() {
    if (isThere()) {
        servers[chosen] = {};
        isListOld = true;
        showHelp("Removed from your servers.");
    }
}

constexpr Item serverItems[] = {
    Action("Join", joinServer).icon(icons::person),
    Info("Now", [](TextWriter &out) { writeState(out, servers[chosen]); }),
    Info("Address", [](TextWriter &out) { out.append(servers[chosen].address); }),
    Info("Password", [](TextWriter &out) { out.append(servers[chosen].password[0] != '\0' ? "Set" : "None"); }),
    Section("Change"),
    Action("Change name", changeName).needs(needs<typingNeeds>),
    Action("Change address", changeAddress).needs(needs<typingNeeds>),
    Action("Change password", changePassword)
        .needs(needs<typingNeeds>)
        .about("The one that the server asks for. Leave it empty for none"),
    Action("Change password for admins", changeAdminPassword)
        .needs(needs<typingNeeds>)
        .about("From the host, when you look after that game too. Leave it empty for none"),
    Action("Remove", removeServer).icon(icons::cross).about("Only from this list. The server itself stays"),
};

Place *freePlace() {
    for (Place &server : servers) {
        if (server.address[0] == '\0') {
            return &server;
        }
    }
    return nullptr;
}

void addServer() {
    if (!freePlace()) {
        showHelp("There is no room for another server. Remove one first.");
        return;
    }
    typeText("Address or friend code", "", [](const char *text) {
        Place *const place = freePlace();
        if (*text != '\0' && place) {
            setAddress(*place, text);
        }
    });
}

void writeRows() {
    isListOld = false;
    writeServers();
    serverRows.clear();
    for (int32_t i = 0; i < mostServers; i++) {
        if (servers[i].address[0] == '\0') {
            continue;
        }
        serverPages[i] = {.title = "Server", .items = serverItems, .opened = [](const Page &page) {
                              chosen = static_cast<int32_t>(&page - serverPages);
                          }};
        serverRows.add(Submenu(serverLabels[i], serverPages[i]).icon(icons::laptop));
    }
    if (serverRows.isEmpty()) {
        serverRows.add(Info("No servers yet", nullptr).about("Add one, or join by address: it is kept here then"));
    }
    serverRows.add(Section("List"));
    serverRows.add(Action("Add a server", addServer)
                       .icon(icons::plus)
                       .needs(needs<typingNeeds>)
                       .about("With its address or its friend code"));
    serverRows.add(Action("Ask them again", searchAll).about("Shows who answers and how many players are there"));
    serversPage.items = serverRows;
}

/* The games are found while their page is open. */
void background() {
    constexpr uint32_t between = 10;
    if (!isTick(between)) {
        return;
    }
    writeGames();
    writeServers();
    if (isListOld) {
        writeRows();
    }
}

} // namespace

const Page gamesPage = {
    .title = "Games nearby",
    .items = gamesItems,
    .opened =
        [](const Page & /*page*/) {
            searchAll();
            writeGames();
        },
    .hasFixedRows = true,
};

Page serversPage = {
    .title = "My servers",
    .opened =
        [](const Page & /*page*/) {
            searchAll();
            writeRows();
        },
};

const Place *findServer(const xl_address &address) {
    for (const Place &server : servers) {
        xl_address own = {};
        if (readAddress(server.address, own) && isSame(own, address)) {
            return &server;
        }
    }
    return nullptr;
}

bool keepServer(const Place &place) {
    xl_address address = {};
    if (!readAddress(place.address, address)) {
        return false;
    }
    for (Place &server : servers) {
        xl_address own = {};
        if (readAddress(server.address, own) && isSame(own, address)) {
            copyText(server.password, place.password);
            return true;
        }
    }
    Place *const room = freePlace();
    if (room) {
        *room = place;
        isListOld = true;
    }
    return room != nullptr;
}

void keepServerAdmin(const Place &place) {
    xl_address address = {};
    for (Place &server : servers) {
        xl_address own = {};
        if (readAddress(place.address, address) && readAddress(server.address, own) && isSame(own, address)) {
            copyText(server.admin, place.admin);
        }
    }
}

} // namespace lan

namespace {

constexpr SlotKeys<lan::mostServers> addressKeys("online_server");
constexpr SlotKeys<lan::mostServers> nameKeys("online_sname");
constexpr SlotKeys<lan::mostServers> passwordKeys("online_spass");
constexpr SlotKeys<lan::mostServers> adminKeys("online_sadmin");

template <typename T, T... i> struct Settings {
    // NOLINTNEXTLINE(readability-identifier-naming): a constant, which the linter does not see in a template
    static constexpr Setting table[] = {
        {addressKeys.text[i], lan::servers[i].address}...,
        {nameKeys.text[i], lan::servers[i].name}...,
        {passwordKeys.text[i], lan::servers[i].password}...,
        {adminKeys.text[i], lan::servers[i].admin}...,
    };
};

} // namespace

const Feature serversFeature = {.settings = __make_integer_seq<Settings, int32_t, lan::mostServers>::table,
                                .background = lan::background};
