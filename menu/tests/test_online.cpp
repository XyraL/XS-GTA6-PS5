#include "check.hpp"
#include "fake_keyboard.hpp"
#include "fake_lan.hpp"

#include "animations/clip.hpp"
#include "animations/clips.hpp"
#include "online/cars.hpp"
#include "online/chat.hpp"
#include "online/puppet.hpp"
#include "online/shots.hpp"
#include "online/together.hpp"
#include "world/density.hpp"

#include <cmath>
#include <set>

/* Playing with others. The network itself is tested with the loader. */

using namespace ol;

namespace {

using Lan = FakeLan;
using Act = OnlineBox::Act;
using Street = FakeStreet;

constexpr Vec3 here = fake::playerPosition;
constexpr auto redCar = static_cast<uint64_t>(VehicleModel::Banshee);

void start(const char *settings = nullptr) {
    test::start(settings);
    Lan::use();
    test::putRest(needs<lan::puppetNeeds, lan::carNeeds, Inventory::weaponNeeds, Vehicle::seatNeeds>);
}

Vec3 beside(float metres) {
    return here + Vec3{.x = metres};
}

/* The one that the menu made last. */
Person newest() {
    return Street::person(Street::next - 1);
}

void open(const char *page) {
    test::openMenu();
    CHECK(test::choose("LINK"));
    if (*page != '\0') {
        CHECK(test::choose(page));
    }
}

float headingOfPerson(const Person &person) {
    return headingOf(person.forward().x, person.forward().y);
}

/* They are written now and then while the menu is closed. */
std::string savedSettings() {
    if (isMenuOpen()) {
        test::press(test::openCombo);
    }
    Lan::frames(310);
    return test::game.saved;
}

} // namespace

/* --- Turning --- */

TEST(rotationsSurviveTheWay) {
    for (int32_t i = 0; i < 400; i++) {
        const float a = static_cast<float>(i) * 0.37F;
        const float b = static_cast<float>(i) * 0.11F;
        xl_rotation rotation = {std::sin(a) * std::cos(b), std::cos(a) * std::cos(b), std::sin(b), std::sin(a * b)};
        const float size = std::sqrt((rotation.x * rotation.x) + (rotation.y * rotation.y) + (rotation.z * rotation.z) +
                                     (rotation.w * rotation.w));
        rotation = {rotation.x / size, rotation.y / size, rotation.z / size, rotation.w / size};
        const lan::Axes axes = lan::Axes::of(rotation);
        const lan::Axes again = lan::Axes::of(axes.rotation());
        CHECK(std::abs(axes.likeness(again) - 1.0F) < 1e-4F);
        CHECK(std::abs(axes.forward.length() - 1.0F) < 1e-4F);
    }
}

TEST(aTurnHasItsAxis) {
    const lan::Axes before;
    const float angle = 0.1F; /* to the west, as headings grow */
    const lan::Axes after = {.right = {.x = std::cos(angle), .y = std::sin(angle)},
                             .forward = {.x = -std::sin(angle), .y = std::cos(angle)},
                             .up = {.z = 1.0F}};
    const Vec3 turn = before.turnTo(after);
    CHECK(std::abs(turn.z - angle) < 0.002F);
    CHECK(std::abs(turn.x) < 1e-5F);
    CHECK(std::abs(before.likeness(after) - std::cos(angle)) < 1e-4F);
}

/* --- The page --- */

TEST(tellsWhetherTheLoaderIsThere) {
    start();
    open("");
    test::frames(10);
    CHECK(test::shows("Not ready"));
    Lan::frames(3);
    CHECK(test::shows("Not in a game"));
}

TEST(hostsAGame) {
    start("online_name=Nova\nonline_password=secret\nonline_practice=3\nonline_most=12\n");
    open("");
    Lan::frames(2);
    CHECK(test::choose("Host a game"));
    Lan::frame();
    const auto hosted = Lan::take(Act::Host);
    CHECK_EQUAL(hosted.size(), 1U);
    CHECK_EQUAL(hosted[0].name, "Nova");
    CHECK_EQUAL(hosted[0].password, "secret");
    CHECK_EQUAL(hosted[0].text, "Nova's game");
    CHECK_EQUAL(hosted[0].number, 12U);
    CHECK_EQUAL(hosted[0].other, 1U);
    const auto practice = Lan::take(Act::Practice);
    CHECK_EQUAL(practice.size(), 1U);
    CHECK_EQUAL(practice[0].number, 3U);

    Lan::join(true);
    Lan::add("Anna", beside(5.0F));
    Lan::frames(3);
    CHECK(test::shows("Test game, 2 players"));
    CHECK(test::choose("Host a game"));
    Lan::frame();
    CHECK(Lan::take(Act::Host).empty());
    CHECK(test::choose("Leave"));
    Lan::frame();
    CHECK_EQUAL(Lan::take(Act::Leave).size(), 1U);
}

TEST(everybodyHasAName) {
    start();
    open("");
    Lan::frames(2);
    CHECK(test::choose("Host a game"));
    Lan::frame();
    const auto hosted = Lan::take(Act::Host);
    CHECK_EQUAL(hosted.size(), 1U);
    CHECK_EQUAL(std::string(hosted[0].name).substr(0, 7), "Player ");
}

TEST(findsAndJoinsGames) {
    start();
    Lan::frames(2);
    open("Games nearby");
    Lan::frame();
    CHECK_EQUAL(Lan::take(Act::Search).size(), 1U);
    OnlineBox::Found found = {.count = 2, .games = {}};
    found.games[0] = {.address = {{192, 168, 0, 9}, XL_PORT},
                      .name = "Bens game",
                      .players = 3,
                      .most_players = 16,
                      .has_password = 0,
                      .version = XL_VERSION};
    found.games[1] = {.address = {{192, 168, 0, 10}, XL_PORT},
                      .name = "Closed",
                      .players = 1,
                      .most_players = 4,
                      .has_password = 1,
                      .version = XL_VERSION};
    Lan::box().found.write(found);
    Lan::frames(12);
    CHECK(test::shows("Bens game, 3 of 16"));
    CHECK(test::shows("Closed, 1 of 4, password"));
    CHECK(test::choose("Closed, 1 of 4, password"));
    Lan::frame();
    CHECK(Lan::take(Act::Join).empty()); /* it asks for the password first */
    CHECK(isTyping());
    fake::Keyboard::confirm("open sesame");
    Lan::frame();
    const auto closed = Lan::take(Act::Join);
    CHECK_EQUAL(closed.size(), 1U);
    CHECK_EQUAL(closed[0].password, "open sesame");
    CHECK(test::choose("Bens game, 3 of 16"));
    Lan::frame();
    const auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(joined[0].address.ip[3], 9);
}

TEST(joinsByAddress) {
    start();
    open("");
    Lan::frames(2);
    CHECK(test::choose("Join by address"));
    fake::Keyboard::confirm("10.0.0.7:40000");
    Lan::frame();
    const auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(joined[0].address.ip[0], 10);
    CHECK_EQUAL(joined[0].address.ip[3], 7);
    CHECK_EQUAL(joined[0].address.port, 40000);
    for (const char *wrong : {"10.0.0", "10.0.0.300", "hello", "10.0.0.1:", "10.0.0.1:99999", "1.2.3.4x"}) {
        CHECK(test::choose("Join by address"));
        fake::Keyboard::confirm(wrong);
        Lan::frame();
        CHECK(Lan::take(Act::Join).empty());
    }
}

/* --- Friends from anywhere --- */

namespace {

const xl_address farAway = {{81, 2, 69, 142}, XL_PORT + 2};

std::string codeOf(const xl_address &address, const char *password) {
    char code[XL_CODE];
    CHECK(xl_write_code(&address, password, code));
    return code;
}

} // namespace

TEST(hostsForFriendsAnywhere) {
    start("online_name=Nova\n");
    open("");
    Lan::frames(2);
    CHECK(test::choose("Host for friends anywhere"));
    Lan::frame();
    auto hosted = Lan::take(Act::Host);
    CHECK_EQUAL(hosted.size(), 1U);
    CHECK(hosted[0].isForAll);
    CHECK_EQUAL(hosted[0].password, "");

    Lan::join(true);
    Lan::status.way = online::Way::Asking;
    Lan::frames(3);
    CHECK(test::shows("Asking your router..."));
    Lan::status.way = online::Way::Open;
    const std::string code = codeOf(farAway, "0000ABC");
    copyText(Lan::status.code, code.c_str());
    copyText(Lan::status.madePassword, "0000ABC");
    Lan::frames(3);
    CHECK(test::shows(code.c_str()));
    CHECK(test::shows(("Your friend code is " + code).c_str()));
    CHECK(test::choose("Host for friends anywhere")); /* shows it again */
    Lan::frame();
    CHECK(Lan::take(Act::Host).empty());
    CHECK(Lan::take(Act::Open).empty());
    CHECK_EQUAL(test::game.help, "Your friend code is " + code);

    /* The next time, the code is the same. */
    Lan::end(XL_LEFT);
    Lan::frames(3);
    CHECK(test::choose("Host for friends anywhere"));
    Lan::frame();
    hosted = Lan::take(Act::Host);
    CHECK_EQUAL(hosted.size(), 1U);
    CHECK_EQUAL(hosted[0].password, "0000ABC");
    CHECK(test::choose("Host a game")); /* and those at home need none */
    Lan::frame();
    hosted = Lan::take(Act::Host);
    CHECK_EQUAL(hosted.size(), 1U);
    CHECK_EQUAL(hosted[0].password, "");
    CHECK(!hosted[0].isForAll);
    CHECK(savedSettings().find("online_code=0000ABC\n") != std::string::npos);
}

TEST(theUsersOwnPasswordCounts) {
    start("online_password=secret\nonline_code=0000ABC\n");
    open("");
    Lan::frames(2);
    CHECK(test::choose("Host for friends anywhere"));
    Lan::frame();
    const auto hosted = Lan::take(Act::Host);
    CHECK_EQUAL(hosted.size(), 1U);
    CHECK_EQUAL(hosted[0].password, "secret");
}

TEST(forgetsAFriendCode) {
    start("online_code=0000ABC\n");
    open("Name and password");
    Lan::frames(2);
    CHECK(test::choose("New friend code"));
    Lan::frame();
    CHECK(savedSettings().find("online_code=0000ABC") == std::string::npos);
}

TEST(tellsWhyFriendsCanNotCome) {
    struct Case {
        online::Way way;
        const char *row;
        const char *note;
    };
    for (const Case &one : {
             Case{online::Way::NoAnswer, "No answer from your router", "Your router does not answer."},
             Case{online::Way::Refused, "Your router said no", "Your router does not let friends in."},
             Case{online::Way::Shared, "Friends can not reach you", "Let one of them host, or use a server."},
             Case{online::Way::NoNetwork, "No answer from your router", "This console has no network."},
         }) {
        start();
        open("");
        Lan::join(true);
        Lan::status.way = one.way;
        Lan::frames(3);
        CHECK(test::shows(one.row));
        CHECK(test::shows(one.note));
        CHECK(test::choose("Host for friends anywhere")); /* asks once more, and the game goes on */
        Lan::frame();
        CHECK(Lan::take(Act::Host).empty());
        CHECK_EQUAL(Lan::take(Act::Open).size(), 1U);
    }
}

TEST(joinsWithAFriendCode) {
    start();
    open("");
    Lan::frames(2);
    const std::string code = codeOf(farAway, "0000ABC");
    std::string typed;
    for (const char letter : code) {
        if (letter != '-') {
            typed += static_cast<char>(std::tolower(letter));
        }
    }
    CHECK(test::choose("Join with a friend code"));
    fake::Keyboard::confirm(typed.c_str());
    Lan::frame();
    auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(int{joined[0].address.ip[0]}, 81);
    CHECK_EQUAL(int{joined[0].address.ip[3]}, 142);
    CHECK_EQUAL(joined[0].address.port, XL_PORT + 2);
    CHECK_EQUAL(joined[0].password, "0000ABC");
    Lan::end(XL_NO_ANSWER);
    Lan::frames(3);
    CHECK(test::shows("Nobody answers. Is the game open? In the same house, use Games nearby."));

    typed[3] = typed[3] == '2' ? '3' : '2';
    CHECK(test::choose("Join with a friend code"));
    fake::Keyboard::confirm(typed.c_str());
    Lan::frame();
    CHECK(Lan::take(Act::Join).empty());
    CHECK_EQUAL(test::game.help, "Something in that code is mistyped. Check each letter.");

    CHECK(test::choose("Join by address")); /* takes one as well */
    fake::Keyboard::confirm(code.c_str());
    Lan::frame();
    joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    Lan::join();
    Lan::frames(3);
    CHECK(savedSettings().find("online_server0=81.2.69.142:38602\n") != std::string::npos); /* to come back later */
    CHECK(savedSettings().find("online_spass0=0000ABC\n") != std::string::npos);
}

TEST(aCodeIsThePasswordAtHome) {
    start();
    open("");
    Lan::frames(2);
    CHECK(test::choose("Join by address"));
    fake::Keyboard::confirm("10.0.0.7");
    Lan::frame();
    Lan::take(Act::Join);
    Lan::end(XL_WRONG_PASSWORD);
    Lan::frames(3);
    fake::Keyboard::confirm(codeOf(farAway, "0000ABC").c_str());
    Lan::frame();
    const auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(int{joined[0].address.ip[0]}, 10);
    CHECK_EQUAL(joined[0].password, "0000ABC");
}

TEST(asksAgainForAWrongPassword) {
    start();
    open("");
    Lan::frames(2);
    CHECK(test::choose("Join by address"));
    fake::Keyboard::confirm("10.0.0.7");
    Lan::frame();
    CHECK_EQUAL(Lan::take(Act::Join).size(), 1U);
    Lan::end(XL_WRONG_PASSWORD); /* so fast that no frame saw it joining */
    Lan::frames(3);
    CHECK(isTyping());
    CHECK_EQUAL(fake::Keyboard::title(), "Password of this game");
    fake::Keyboard::confirm("right");
    Lan::frame();
    const auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(joined[0].address.ip[3], 7);
    CHECK_EQUAL(joined[0].password, "right");
    Lan::join();
    Lan::frames(3);
    CHECK(savedSettings().find("online_server0=10.0.0.7\n") != std::string::npos); /* it is kept */
    CHECK(savedSettings().find("online_spass0=right\n") != std::string::npos);
    CHECK(savedSettings().find("online_sname0=Test game\n") != std::string::npos);
}

TEST(joinsTheLastGameAgain) {
    start("online_address=10.0.0.9:40000\nonline_last_pass=secret\n");
    open("");
    Lan::frames(2);
    CHECK(test::choose("Join the last game again"));
    Lan::frame();
    const auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(joined[0].address.ip[3], 9);
    CHECK_EQUAL(joined[0].address.port, 40000);
    CHECK_EQUAL(joined[0].password, "secret");
}

TEST(thereIsNoLastGameAtFirst) {
    start();
    open("");
    Lan::frames(2);
    CHECK(test::choose("Join the last game again"));
    Lan::frame();
    CHECK(Lan::take(Act::Join).empty());
    CHECK_EQUAL(test::game.help, "You have not joined a game yet.");
}

/* --- Coming back --- */

namespace {

void joinAndLose(xl_reason reason) {
    open("");
    Lan::frames(2);
    CHECK(test::choose("Join the last game again"));
    Lan::frame();
    CHECK_EQUAL(Lan::take(Act::Join).size(), 1U);
    Lan::join();
    Lan::frames(3);
    Lan::end(reason);
    Lan::frames(3);
    CHECK(Lan::take(Act::Join).empty());
}

} // namespace

TEST(comesBackAfterTheConnectionBroke) {
    start("online_address=10.0.0.9\n");
    joinAndLose(XL_LOST);
    CHECK(test::shows("Joining again..."));
    for (int32_t i = 0; i < 3; i++) { /* the server is not there yet */
        Lan::frames(160);
        CHECK_EQUAL(Lan::take(Act::Join).size(), 1U);
        Lan::end(XL_NO_ANSWER);
        Lan::frames(3);
    }
    Lan::frames(160);
    CHECK_EQUAL(Lan::take(Act::Join).size(), 1U);
    Lan::join();
    Lan::frames(1200);
    CHECK(Lan::take(Act::Join).empty());
    CHECK(!test::shows("Joining again..."));
}

TEST(givesUpAfterAWhile) {
    start("online_address=10.0.0.9\n");
    joinAndLose(XL_LOST);
    size_t tries = 0;
    for (int32_t i = 0; i < 40; i++) {
        Lan::frames(160);
        const size_t more = Lan::take(Act::Join).size();
        CHECK(more <= 1);
        tries += more;
        if (more != 0) {
            Lan::end(XL_NO_ANSWER);
        }
    }
    CHECK_EQUAL(tries, 20U);
    CHECK(test::shows("Not in a game"));
}

TEST(doesNotComeBackWhenItShouldNot) {
    for (const xl_reason reason : {XL_LEFT, XL_KICKED, XL_CLOSED}) {
        start("online_address=10.0.0.9\n");
        joinAndLose(reason);
        Lan::frames(1000);
        CHECK(Lan::take(Act::Join).empty());
    }
    start("online_address=10.0.0.9\nonline_come_back=0\n");
    joinAndLose(XL_LOST);
    Lan::frames(1000);
    CHECK(Lan::take(Act::Join).empty());

    start("online_address=10.0.0.9\n");
    joinAndLose(XL_LOST);
    CHECK(test::choose("Leave"));
    Lan::frames(1000);
    CHECK(Lan::take(Act::Join).empty());
}

TEST(aHostDoesNotComeBack) {
    start("online_address=10.0.0.9\n");
    Lan::frames(2);
    Lan::join(true);
    Lan::frames(3);
    Lan::end(XL_LOST);
    Lan::frames(1000);
    CHECK(Lan::take(Act::Join).empty());
}

TEST(joinsTheServerThatCameWithTheFile) {
    start();
    online::Invite invite;
    copyText(invite.address, "192.168.0.20");
    copyText(invite.password, "team");
    Lan::box().invite.write(invite);
    Lan::frames(3);
    auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(joined[0].address.ip[3], 20);
    CHECK_EQUAL(joined[0].password, "team");
    Lan::end(XL_NO_ANSWER); /* the server starts a little later */
    Lan::frames(160);
    CHECK_EQUAL(Lan::take(Act::Join).size(), 1U);
    Lan::join();
    Lan::frames(1000);
    CHECK(Lan::take(Act::Join).empty());
    CHECK(savedSettings().find("online_server0=192.168.0.20\n") != std::string::npos);
    Lan::end(XL_LEFT);
    Lan::frames(1000);
    CHECK(Lan::take(Act::Join).empty()); /* only once */
}

/* --- The servers of the user --- */

TEST(asksItsServersWhoIsThere) {
    start("online_server0=10.0.0.7\nonline_sname0=Home\nonline_spass0=secret\nonline_server3=10.0.0.8:40000\n");
    Lan::frames(2);
    open("My servers");
    Lan::frame();
    CHECK_EQUAL(Lan::take(Act::Ask).size(), 2U);
    CHECK_EQUAL(Lan::take(Act::Search).size(), 1U);
    OnlineBox::Found found = {.count = 1, .games = {}};
    found.games[0] = {.address = {{10, 0, 0, 7}, XL_PORT},
                      .name = "Server",
                      .players = 3,
                      .most_players = 32,
                      .has_password = 1,
                      .version = XL_VERSION};
    Lan::box().found.write(found);
    Lan::frames(12);
    CHECK(test::shows("Home: 3 of 32 players"));
    CHECK(test::shows("10.0.0.8:40000: no answer"));
    CHECK(test::choose("Home: 3 of 32 players"));
    Lan::frame();
    CHECK(test::choose("Join"));
    Lan::frame();
    const auto joined = Lan::take(Act::Join);
    CHECK_EQUAL(joined.size(), 1U);
    CHECK_EQUAL(joined[0].address.ip[3], 7);
    CHECK_EQUAL(joined[0].password, "secret");
}

TEST(serversAreAddedAndRemoved) {
    start();
    Lan::frames(2);
    open("My servers");
    CHECK(test::shows("No servers yet"));
    CHECK(test::choose("Add a server"));
    fake::Keyboard::confirm("nonsense");
    CHECK(test::shows("No servers yet"));
    CHECK(test::choose("Add a server"));
    fake::Keyboard::confirm("203.0.113.5:38600");
    Lan::frames(12);
    CHECK(test::shows("203.0.113.5: no answer"));
    CHECK(test::choose("Add a server"));
    fake::Keyboard::confirm("203.0.113.5");
    CHECK_EQUAL(test::game.help, "You have this server already.");
    Lan::frames(12);
    CHECK(test::choose("203.0.113.5: no answer"));
    CHECK(test::choose("Change name"));
    fake::Keyboard::confirm("Friends");
    CHECK(test::choose("Change password"));
    fake::Keyboard::confirm("abc");
    const std::string saved = savedSettings();
    CHECK(saved.find("online_sname0=Friends\n") != std::string::npos);
    CHECK(saved.find("online_spass0=abc\n") != std::string::npos);
    test::openMenu(); /* where it was closed */
    test::press(buttons::circle);
    Lan::frames(120);
    CHECK(test::choose("Friends: no answer"));
    CHECK(test::choose("Remove"));
    CHECK(test::choose("Join"));
    CHECK_EQUAL(test::game.help, "You have removed this server.");
    Lan::frame();
    CHECK(Lan::take(Act::Join).empty());
    test::press(buttons::circle);
    Lan::frames(12);
    CHECK(test::shows("No servers yet"));
    CHECK(savedSettings().find("203.0.113.5") == std::string::npos);
}

/* --- Other players --- */

TEST(othersWalkAround) {
    start();
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(40);
    CHECK_EQUAL(Street::next, 1);
    const Person person = newest();
    CHECK(person.distanceTo(beside(8.0F)) < 0.7F);

    xl_player_state &state = Lan::view.players[anna].state;
    for (const float speed : {1.4F, 3.5F, 6.3F}) { /* on a circle */
        float worst = 0.0F;
        const int32_t before = Lan::moves;
        for (int32_t i = 0; i < 300; i++) {
            const float angle = static_cast<float>(i) * 0.02F;
            state.velocity = {std::cos(angle) * speed, std::sin(angle) * speed, 0.0F};
            state.heading = withinTurn(angle - (pi / 2.0F));
            Lan::frame();
            if (i > 60) {
                worst = std::max(worst, person.distanceTo(lan::vectorOf(state.position)));
            }
        }
        CHECK(worst < 1.0F);
        CHECK_EQUAL(Lan::moves, before); /* it walks, and is not put there */
        CHECK(std::abs(std::cos(headingOfPerson(person)) - std::cos(state.heading)) < 0.2F);
    }
    state.velocity = {};
    Lan::frames(90);
    const int32_t walks = Lan::walks;
    Lan::frames(60);
    CHECK_EQUAL(Lan::walks, walks); /* stands still */
    CHECK(person.distanceTo(lan::vectorOf(state.position)) < 0.7F);

    state.position = {here.x + 60.0F, here.y, here.z}; /* somewhere else at once */
    Lan::frames(2);
    CHECK(person.distanceTo(lan::vectorOf(state.position)) < 0.5F);

    Lan::view.players[anna] = {};
    Lan::frames(2);
    CHECK(Street::isGone(person));
}

TEST(ordersStayFew) {
    start();
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(40);
    Lan::view.players[anna].state.velocity = {.x = 1.4F, .y = 0.0F, .z = 0.0F};
    Lan::walks = 0;
    Lan::frames(150);
    CHECK(Lan::walks >= 3);
    CHECK(Lan::walks <= 10);
}

TEST(showsOnlySoMany) {
    start("online_shown=12\nonline_story=3\n");
    Lan::join();
    for (int32_t i = 0; i < 25; i++) {
        char name[16];
        TextWriter(name).append("Player ", i);
        CHECK(Lan::add(name, beside(5.0F + static_cast<float>(i) * 2.0F)) > 0);
    }
    Lan::frames(600);
    CHECK_EQUAL(Street::next, 12);
    for (int32_t slot = 0; slot < Street::next; slot++) {
        CHECK(Street::person(slot).distanceTo(here) < 31.0F); /* the nearest ones */
    }
}

TEST(farAndHiddenPlayersAreNotThere) {
    start();
    Lan::join();
    const int32_t far = Lan::add("Far", beside(900.0F));
    const int32_t hidden = Lan::add("Hidden", beside(5.0F));
    Lan::view.players[hidden].state.flags = XL_HIDDEN;
    Lan::frames(60);
    CHECK_EQUAL(Street::next, 0);
    Lan::view.players[hidden].state.flags = 0;
    Lan::frames(90);
    CHECK_EQUAL(Street::next, 1);
    Lan::view.players[far].state.position = Lan::view.players[hidden].state.position;
    Lan::frames(90);
    CHECK_EQUAL(Street::next, 2);
}

TEST(comesBackWhenTheGameTakesSomebodyAway) {
    start();
    Lan::join();
    Lan::add("Anna", beside(8.0F));
    Lan::frames(40);
    CHECK_EQUAL(Street::next, 1);
    newest().remove();
    Lan::frames(120);
    CHECK_EQUAL(Street::next, 2);
    CHECK(static_cast<bool>(newest()));
}

TEST(diesAndLives) {
    start();
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(40);
    const Person person = newest();
    Street::bringOut(0);
    Lan::view.players[anna].state.flags = XL_DEAD;
    Lan::frames(3);
    CHECK(!person.isAlive());
    Lan::frames(100);
    CHECK(!person.isAlive());
    Lan::view.players[anna].state.flags = 0;
    Lan::frames(70);
    CHECK(person.isAlive());
}

/* --- Fighting --- */

TEST(tellsWhomThePlayerHits) {
    start();
    static bool isOurs;
    isOurs = true;
    test::put(menu::natives::entityHurtBy, +[](NativeContext *context) { context->result[0].u = isOurs ? 1 : 0; });
    test::put(menu::natives::entityForgetHurt, +[](NativeContext *) {});
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(40);
    const Person person = newest();
    CHECK(Lan::take(Act::Hit).empty());
    CHECK(!Lan::bodyOf(person).isInvincible);
    Lan::bodyOf(person).health -= 50; /* of 200 */
    Lan::frames(3);
    auto hits = Lan::take(Act::Hit);
    CHECK_EQUAL(hits.size(), 1U);
    CHECK_EQUAL(hits[0].player, anna);
    CHECK_EQUAL(hits[0].number, 25U);
    CHECK_EQUAL(person.health(), 200); /* the other player decides what is left */

    Lan::bodyOf(person).health = 0;
    Lan::frames(2);
    hits = Lan::take(Act::Hit);
    CHECK_EQUAL(hits.size(), 1U);
    CHECK_EQUAL(hits[0].number, 100U);
    Lan::frames(70);
    CHECK(person.isAlive());

    isOurs = false; /* somebody from the street */
    Lan::bodyOf(person).health -= 50;
    Lan::frames(3);
    CHECK(Lan::take(Act::Hit).empty());

    Lan::status.isPvp = false;
    Lan::frames(2);
    CHECK(Lan::bodyOf(person).isInvincible);
}

TEST(othersHurtThePlayer) {
    start();
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(20);
    const Player player = Player::current();
    Lan::bodyOf(player).health = 200;
    Lan::tell({.kind = XL_EVENT_HIT, .player = static_cast<uint8_t>(anna), .number = 25});
    Lan::frames(2);
    CHECK_EQUAL(player.health(), 150);
    Lan::status.isPvp = false;
    Lan::frames(2);
    Lan::tell({.kind = XL_EVENT_HIT, .player = static_cast<uint8_t>(anna), .number = 25});
    Lan::frames(2);
    CHECK_EQUAL(player.health(), 150);
}

/* Somebody with a gun, whose bullets are counted. */
int32_t shooter() {
    static uint8_t gun;
    test::put(menu::addresses::weaponFind, +[](Weapon) { return reinterpret_cast<uintptr_t>(&gun); });
    test::put(natives::pedHasWeapon, +[](NativeContext *context) { context->result[0].u = 1; });
    Lan::join();
    const int32_t player = Lan::add("Anna", beside(8.0F));
    Lan::view.players[player].state.weapon = static_cast<uint32_t>(Weapon::Duke1922);
    Lan::frames(40);
    return player;
}

/* They only are to be seen, as the others tell whom they hit. */
TEST(othersShoot) {
    using Bullet = test::Recorded<menu::natives::bulletPast>;
    start();
    static int32_t aims;
    aims = 0;
    test::put(menu::natives::pedWalkAiming, +[](NativeContext *) { aims++; });
    Bullet::use();
    const int32_t anna = shooter();
    xl_player_state &state = Lan::view.players[anna].state;
    state.flags = XL_AIMING;
    state.aim = {here.x + 20.0F, here.y, here.z};
    Lan::frames(20);
    CHECK_EQUAL(aims, 1);
    CHECK_EQUAL(Bullet::count, 0);
    for (int32_t i = 0; i < 5; i++) {
        state.shots++;
        Lan::frames(4);
    }
    CHECK_EQUAL(Bullet::count, 5);
    const Vec3 from = Bullet::argument<Vec3>(0);
    const Vec3 to = Bullet::argument<Vec3>(2);
    CHECK(from.distance(beside(8.0F)) < 1.5F);
    CHECK(to.distance(beside(20.0F)) < 0.01F);
    CHECK_EQUAL(Bullet::args[4].i, 0); /* no damage */
    CHECK_EQUAL(Bullet::args[6].u, static_cast<uint64_t>(Weapon::Duke1922));
    CHECK_EQUAL(Bullet::args[7].u, newest().handle().lo);
    CHECK_EQUAL(Bullet::args[12].u, newest().handle().lo); /* and not through themselves */
    state.flags = 0;
    Lan::frames(30);
    CHECK_EQUAL(Bullet::count, 5);

    state.shots += 3; /* without having aimed before */
    Lan::frames(10);
    CHECK_EQUAL(Bullet::count, 8);
}

TEST(theirBulletsHaveATrail) {
    using Light = test::Recorded<menu::natives::light>;
    start("online_trails=1\n");
    Light::use();
    test::putRest(needs<lan::trailNeeds>);
    const int32_t anna = shooter();
    Light::count = 0;
    xl_player_state &state = Lan::view.players[anna].state;
    state.aim = {here.x + 60.0F, here.y, here.z};
    state.shots++;
    Lan::frames(3);
    CHECK(Light::count >= 1);
    const int32_t flashes = Light::count;
    Lan::frames(30);
    CHECK_EQUAL(Light::count, flashes);
}

/* A game without the better bullet still has the plain one. */
TEST(theyShootWithThePlainBulletToo) {
    using Bullet = test::Recorded<menu::natives::bullet>;
    start();
    test::remove(menu::natives::bulletPast);
    Bullet::use();
    const int32_t anna = shooter();
    Lan::view.players[anna].state.aim = {here.x + 20.0F, here.y, here.z};
    Lan::view.players[anna].state.shots += 2;
    Lan::frames(10);
    CHECK_EQUAL(Bullet::count, 2);
}

/* The engine of a car is louder than their gun, but they are seen to shoot out of it. */
TEST(othersShootOutOfACar) {
    using Bullet = test::Recorded<menu::natives::bulletPast>;
    start();
    Street::addModel(redCar);
    Bullet::use();
    const int32_t anna = shooter();
    Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(8.0F), redCar);
    xl_player_state &state = Lan::view.players[anna].state;
    state.vehicle = 0x201;
    state.seat = XL_DRIVER;
    Lan::frames(60);
    state.flags = XL_AIMING;
    state.aim = {here.x + 30.0F, here.y, here.z};
    state.shots += 2;
    Lan::frames(10);
    CHECK_EQUAL(Bullet::count, 2);
    CHECK_EQUAL(Bullet::args[14].u, lan::cars.find(0x201).handle().lo);
}

/* --- What players do with each other --- */

void tellTogether(int32_t from, const xl_together &what) {
    xl_event event = {.kind = XL_EVENT_CUSTOM, .player = static_cast<uint8_t>(from)};
    event.number = XL_TOGETHER;
    event.size = XL_TOGETHER_SIZE;
    xl_write_together(&what, event.bytes);
    Lan::tell(event);
    Lan::frames(2);
}

/* What the menu told all others, of one kind. */
std::vector<xl_together> told(xl_deed deed) {
    std::vector<xl_together> found;
    for (const OnlineBox::Order &order : Lan::take(Act::Together)) {
        if (order.together.deed == deed) {
            found.push_back(order.together);
        }
    }
    return found;
}

TEST(everybodyHasAJob) {
    start("online_job=1\n");
    Lan::join();
    Lan::frames(70);
    const auto jobs = told(XL_DEED_JOB);
    CHECK_EQUAL(jobs.size(), 1U);
    CHECK_EQUAL(jobs[0].number, static_cast<uint32_t>(XL_JOB_POLICE));
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(5);
    CHECK(!test::shows("Medic"));
    tellTogether(anna, {.deed = XL_DEED_JOB, .player = XL_NOBODY, .is_on = 1, .number = XL_JOB_MEDIC, .place = {}});
    CHECK_EQUAL(static_cast<int32_t>(lan::roleOf(anna).job), static_cast<int32_t>(XL_JOB_MEDIC));
    tellTogether(anna, {.deed = XL_DEED_JOB, .player = XL_NOBODY, .is_on = 1, .number = 4'000, .place = {}});
    CHECK_EQUAL(static_cast<int32_t>(lan::roleOf(anna).job), static_cast<int32_t>(XL_JOB_NONE));

    /* Somebody who is new gets to know it too. */
    Lan::tell({.kind = XL_EVENT_JOINED, .player = static_cast<uint8_t>(anna)});
    Lan::frames(70);
    CHECK_EQUAL(told(XL_DEED_JOB).size(), 1U);
}

TEST(nobodyIsToldAboutNoJob) {
    start();
    Lan::join();
    Lan::frames(100);
    CHECK(Lan::take(Act::Together).empty());
}

TEST(anAdminBesideThePlayerHasHandcuffs) {
    using Cuffs = test::Recorded<menu::natives::pedHandcuffs>;
    start();
    Lan::join();
    Cuffs::use();
    const xl_together cuff = {.deed = XL_DEED_CUFF, .player = Lan::me, .is_on = 1, .number = 0, .place = {}};
    const int32_t ben = Lan::add("Ben", beside(40.0F));
    const int32_t anna = Lan::add("Anna", beside(2.0F));
    Lan::view.players[ben].level = XL_ADMIN;
    Lan::view.players[anna].level = XL_ADMIN;
    Lan::frames(3);
    tellTogether(ben, cuff); /* too far away */
    CHECK_EQUAL(Cuffs::count, 0);
    xl_together other = cuff;
    other.player = 9;
    tellTogether(anna, other); /* somebody else */
    CHECK_EQUAL(Cuffs::count, 0);
    tellTogether(anna, cuff);
    CHECK_EQUAL(Cuffs::count, 1);
    CHECK_EQUAL(Cuffs::args[2].u, 1U);
    const auto tells = told(XL_DEED_CUFFED);
    CHECK(tells.size() == 1 && tells[0].is_on == 1);

    open("Roleplay");
    CHECK(test::choose("Get out of handcuffs"));
    Lan::frames(2);
    CHECK_EQUAL(Cuffs::args[2].u, 0U);
    CHECK(told(XL_DEED_CUFFED).size() == 1);

    /* And nothing stays when the game is over. */
    tellTogether(anna, cuff);
    CHECK_EQUAL(Cuffs::args[2].u, 1U);
    Lan::end(XL_KICKED);
    Lan::frames(3);
    CHECK_EQUAL(Cuffs::args[2].u, 0U);
}

/* Whatever their menu sends. A setting from a test version does not bring it back. */
TEST(onlyAdminsPutSomebodyInHandcuffs) {
    using Cuffs = test::Recorded<menu::natives::pedHandcuffs>;
    start("online_acts=1\n");
    Lan::join();
    Cuffs::use();
    const int32_t anna = Lan::add("Anna", beside(2.0F));
    Lan::frames(3);
    const auto everyDeed = [anna] {
        for (uint32_t deed = 0; deed < 256; deed++) {
            if (deed != XL_DEED_JOB && deed != XL_DEED_MEET && deed != XL_DEED_HANDS && deed != XL_DEED_CUFFED) {
                tellTogether(anna, {.deed = static_cast<uint8_t>(deed),
                                    .player = Lan::me,
                                    .is_on = 1,
                                    .number = static_cast<uint32_t>(Weapon::Duke1922),
                                    .place = {}});
            }
        }
    };
    everyDeed();
    CHECK_EQUAL(Cuffs::count, 0);
    CHECK(told(XL_DEED_CUFFED).empty());
    Lan::view.players[anna].level = XL_OWNER;
    everyDeed();
    CHECK_EQUAL(Cuffs::count, 1);
}

TEST(onlyAdminsSeeTheRowsForHandcuffs) {
    start();
    test::Recorded<menu::natives::pedHandcuffs>::use();
    Lan::join();
    Lan::frames(2);
    Lan::add("Anna", beside(2.0F));
    Lan::frames(5);
    open("Players");
    CHECK(test::choose("Anna"));
    CHECK(test::shows("Job"));
    CHECK(!test::shows("Handcuffs on or off"));
    CHECK(!test::shows("Give them a gun like yours"));
    CHECK(Lan::take(Act::Together).empty());
    test::press(buttons::circle);
    Lan::status.level = XL_ADMIN;
    Lan::frames(3);
    CHECK(test::choose("Anna"));
    CHECK(test::choose("Handcuffs on or off"));
    Lan::frames(2);
    CHECK_EQUAL(told(XL_DEED_CUFF).size(), 1U);
    /* And no longer when somebody takes that away while the page is open. */
    Lan::status.level = XL_GUEST;
    Lan::frames(3);
    test::choose("Handcuffs on or off");
    Lan::frames(2);
    CHECK(told(XL_DEED_CUFF).empty());
}

TEST(othersShowTheirHandcuffsAndHands) {
    using Cuffs = test::Recorded<menu::natives::pedHandcuffs>;
    using Hands = test::Recorded<menu::natives::pedHandsUp>;
    start();
    Lan::join();
    Cuffs::use();
    Hands::use();
    const int32_t anna = Lan::add("Anna", beside(5.0F));
    Lan::frames(40);
    tellTogether(anna, {.deed = XL_DEED_CUFFED, .player = XL_NOBODY, .is_on = 1, .number = 0, .place = {}});
    Lan::frames(3);
    CHECK_EQUAL(Cuffs::count, 1);
    CHECK_EQUAL(Cuffs::args[0].u, newest().handle().lo);
    tellTogether(anna, {.deed = XL_DEED_HANDS, .player = XL_NOBODY, .is_on = 1, .number = 0, .place = {}});
    Lan::frames(30);
    CHECK_EQUAL(Hands::count, 1);
    CHECK_EQUAL(Hands::args[0].u, newest().handle().lo);
}

TEST(theHandsGoDownWhenThePlayerWalks) {
    using Hands = test::Recorded<menu::natives::pedHandsUp>;
    start();
    Hands::use();
    Lan::join();
    open("Roleplay");
    CHECK(test::choose("Hands up"));
    Lan::frames(3);
    CHECK_EQUAL(Hands::count, 1);
    auto tells = told(XL_DEED_HANDS);
    CHECK(tells.size() == 1 && tells[0].is_on == 1);
    CHECK(test::choose("Hands up"));
    Lan::frames(3);
    tells = told(XL_DEED_HANDS);
    CHECK(tells.size() == 1 && tells[0].is_on == 0);
}

TEST(everybodyMeetsAtAPlace) {
    start();
    Lan::join();
    Lan::frames(2); /* whoever was here before is gone */
    const int32_t anna = Lan::add("Anna", beside(200.0F));
    Lan::frames(20);
    open("Meeting place");
    CHECK(test::shows("None"));
    const Vec3 place = beside(200.0F);
    tellTogether(anna,
                 {.deed = XL_DEED_MEET, .player = XL_NOBODY, .is_on = 1, .number = 0, .place = lan::packed(place)});
    CHECK(test::shows("Anna, 200 m away"));
    tellTogether(anna, {.deed = XL_DEED_MEET, .player = XL_NOBODY, .is_on = 0, .number = 0, .place = {}});
    CHECK(test::shows("None"));
    CHECK(test::choose("Meet me here"));
    Lan::frames(2);
    const auto meets = told(XL_DEED_MEET);
    CHECK(meets.size() == 1 && meets[0].is_on == 1);
    CHECK(lan::vectorOf(meets[0].place).distance(here) < 0.01F);
    CHECK(test::shows("Yours"));
}

/* Only what is beside them, and what they look like stays as it was. */
TEST(whatSomebodySaysIsAboveThem) {
    start();
    Lan::join();
    Lan::frames(2); /* whoever was here before is gone */
    const int32_t anna = Lan::add("Anna", beside(200.0F));
    Lan::frames(20);
    CHECK_EQUAL(std::string(lan::saidBy(anna)), "");
    xl_event event = {.kind = XL_EVENT_CHAT, .player = XL_NOBODY};
    std::strcpy(event.text, "* Anna waves");
    Lan::tell(event);
    Lan::frames(2);
    CHECK_EQUAL(std::string(lan::saidBy(anna)), "waves");
    event.player = static_cast<uint8_t>(anna);
    std::strcpy(event.text, "This is a long line, much too long to fit above the head of anybody.");
    Lan::tell(event);
    Lan::frames(2);
    CHECK_EQUAL(std::string(lan::saidBy(anna)), "This is a long line, much too long to fi...");
    Lan::frames(300);
    CHECK_EQUAL(std::string(lan::saidBy(anna)), "");
}

/* --- Cars --- */

TEST(othersDrive) {
    start();
    Lan::join();
    Street::addModel(redCar);
    const int32_t anna = Lan::add("Anna", beside(10.0F));
    const int32_t place = Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(10.0F), redCar);
    xl_player_state &state = Lan::view.players[anna].state;
    state.vehicle = 0x201;
    state.seat = XL_DRIVER;
    Lan::frames(60);
    CHECK_EQUAL(Street::carModels.size(), 1U);
    const Vehicle car = lan::cars.find(0x201);
    CHECK(static_cast<bool>(car));
    Lan::frames(30);
    Person driver;
    for (int32_t slot = 0; slot < Street::next; slot++) {
        if (Street::isIn(Street::person(slot), car, seats::driver)) {
            driver = Street::person(slot);
        }
    }
    CHECK(static_cast<bool>(driver));
    CHECK(Lan::bodyOf(driver).isVisible);

    /* A turn to the left at 15 m/s. */
    xl_vehicle_state &move = Lan::view.vehicles[place].state;
    float worst = 0.0F;
    float worstTurn = 1.0F;
    Lan::moves = 0;
    for (int32_t i = 0; i < 300; i++) {
        const float angle = static_cast<float>(i) * Lan::step * 0.5F;
        move.velocity = {-std::sin(angle) * 15.0F, std::cos(angle) * 15.0F, 0.0F};
        move.rotation = {0.0F, 0.0F, std::sin(angle / 2.0F), std::cos(angle / 2.0F)};
        move.spin = {0.0F, 0.0F, 0.5F};
        state.position = move.position;
        Lan::frame();
        if (i > 30) {
            worst = std::max(worst, car.distanceTo(lan::vectorOf(move.position)));
            worstTurn = std::min(worstTurn, lan::Axes::of(car).likeness(lan::Axes::of(move.rotation)));
        }
    }
    CHECK(worst < 0.6F);
    CHECK(worstTurn > 0.995F);
    CHECK_EQUAL(Lan::moves, 0);

    state.vehicle = XL_NO_VEHICLE; /* gets out */
    Lan::frames(3);
    Lan::view.vehicles[place] = {};
    Lan::frames(3);
    CHECK(Street::isGone(car));
}

TEST(sharesTheCarOfThePlayer) {
    start();
    Lan::join();
    const Vehicle car = Street::addCar(beside(3.0F));
    Lan::frames(3);
    CHECK_EQUAL(Lan::box().own[0].value.version, 0U);
    Street::sit(Player::current(), car, seats::driver);
    Lan::frames(3);
    CHECK_EQUAL(Lan::box().own[0].value.version, 1U);
    CHECK_EQUAL(Lan::box().own[0].value.build.model, car.model());
    Lan::box().given[0] = {.serial = Lan::box().own[0].value.serial, .id = 0x105};
    Lan::frames(2);
    CHECK_EQUAL(lan::cars.idOf(car), 0x105);
    CHECK_EQUAL(Lan::box().me.value.state.vehicle, 0x105);
    CHECK_EQUAL(Lan::box().me.value.state.seat, XL_DRIVER);
    CHECK_EQUAL(Lan::box().moves[0].value.state.position.x, car.position().x);

    Street::getOut(Player::current()); /* it stays with this player until somebody else drives it */
    Lan::frames(3);
    CHECK(Lan::box().own[0].value.version != 0);
    const int32_t anna = Lan::add("Anna", beside(3.0F));
    const int32_t place = Lan::addCar(0x105, Lan::me, beside(3.0F), car.model());
    Lan::frames(3);
    CHECK(!lan::cars.isOthers(car));
    Lan::view.vehicles[place].owner = static_cast<uint8_t>(anna);
    Lan::frames(3);
    CHECK_EQUAL(Lan::box().own[0].value.version, 0U);
    CHECK(lan::cars.isOthers(car));
    CHECK_EQUAL(lan::cars.find(0x105).handle().lo, car.handle().lo);

    Lan::view.vehicles[place].owner = Lan::me; /* and back */
    Lan::frames(3);
    CHECK(!lan::cars.isOthers(car));
    CHECK_EQUAL(Lan::box().own[0].value.adopted, 0x105);
    CHECK_EQUAL(lan::cars.idOf(car), 0x105);
}

TEST(theDriverKeepsTheSeat) {
    start();
    Lan::join();
    Street::addModel(redCar);
    const int32_t anna = Lan::add("Anna", beside(10.0F));
    Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(10.0F), redCar);
    Lan::view.players[anna].state.vehicle = 0x201;
    Lan::view.players[anna].state.seat = XL_DRIVER;
    Lan::frames(60);
    const Vehicle car = lan::cars.find(0x201);
    Street::sit(Player::current(), car, seats::driver);
    Lan::frames(25);
    CHECK(Street::isIn(Player::current(), car, seats::passenger));
}

/* --- Getting in with somebody --- */

namespace {

using Enter = Street::Enter;

struct Lift {
    int32_t anna;
    int32_t place; /* of the car in the view */
    Vehicle car;

    /* Anna sits in a car some metres away. */
    static Lift at(float metres) {
        start();
        Lan::join();
        Street::addModel(redCar);
        const int32_t anna = Lan::add("Anna", beside(metres));
        Lan::frames(40); /* or the pretended game makes her and the car at once, and mixes them up */
        const int32_t place = Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(metres), redCar);
        Lan::view.players[anna].state.vehicle = 0x201;
        Lan::view.players[anna].state.seat = XL_DRIVER;
        Lan::frames(60);
        Street::Entities::listAs(EntityKind::Vehicle);
        Enter::use();
        const Vehicle car = lan::cars.find(0x201);
        for (int32_t slot = 0; slot < Street::next; slot++) { /* the list has everybody here, also those inside */
            if (Street::isIn(Street::person(slot), car, seats::driver)) {
                Street::place(slot, beside(90.0F));
            }
        }
        return {.anna = anna, .place = place, .car = car};
    }
};

void pressTriangle() {
    Lan::frame(buttons::triangle);
    Lan::frame();
}

bool isTriangleHidden() {
    return (ol_core_pad(buttons::triangle, 0, 0, 0, 0).hidden & buttons::triangle) != 0;
}

} // namespace

TEST(getsInBesideTheDriver) {
    const Lift lift = Lift::at(4.0F);
    CHECK(static_cast<bool>(lift.car));
    Lan::frame();
    CHECK(isTriangleHidden()); /* or else the game pulls Anna out */
    pressTriangle();
    CHECK_EQUAL(Enter::count, 1);
    CHECK_EQUAL(Enter::args[2].u, lift.car.handle().lo);
    CHECK_EQUAL(Enter::args[5].i, seats::passenger);
    Lan::frames(20);
    CHECK_EQUAL(Enter::count, 1);
    CHECK(!Player::current().vehicle());
    Street::sit(Player::current(), lift.car, seats::passenger); /* the game did it */
    Lan::frames(30);
    CHECK(Street::isIn(Player::current(), lift.car, seats::passenger));
    CHECK(!isTriangleHidden()); /* to get out again */
    CHECK_EQUAL(Lan::box().me.value.state.vehicle, 0x201);
    CHECK_EQUAL(Lan::box().me.value.state.seat, seats::passenger);
}

TEST(takesTheNextSeat) {
    Lift::at(4.0F);
    const int32_t ben = Lan::add("Ben", beside(4.0F));
    Lan::view.players[ben].state.vehicle = 0x201;
    Lan::view.players[ben].state.seat = seats::passenger;
    pressTriangle();
    CHECK_EQUAL(Enter::count, 1);
    CHECK_EQUAL(Enter::args[5].i, 1);
}

TEST(sitsDownWhenTheWayTakesTooLong) {
    const Lift lift = Lift::at(4.0F);
    pressTriangle();
    Lan::frames(200);
    CHECK(Street::isIn(Player::current(), lift.car, seats::passenger));
}

TEST(jumpsIntoACarThatDrivesOff) {
    const Lift lift = Lift::at(4.0F);
    Lan::view.vehicles[lift.place].state.velocity = {.x = 5.0F, .y = 0.0F, .z = 0.0F};
    Lan::frames(5);
    pressTriangle();
    CHECK_EQUAL(Enter::count, 0);
    CHECK(Street::isIn(Player::current(), lift.car, seats::passenger));
}

TEST(canStayOutside) {
    Lift::at(4.0F);
    pressTriangle();
    Lan::frames(20);
    pressTriangle(); /* once more: no */
    Lan::frames(200);
    CHECK(!Player::current().vehicle());
}

TEST(otherCarsAreForTheGame) {
    const Lift lift = Lift::at(6.0F);
    Street::addCar(beside(2.0F)); /* nearer, and empty */
    Lan::frame();
    CHECK(!isTriangleHidden());
    pressTriangle();
    CHECK_EQUAL(Enter::count, 0);
    Street::place(Street::next - 1, beside(-60.0F));
    Lan::frame();
    CHECK(isTriangleHidden());
    Lan::view.players[lift.anna].state.vehicle = XL_NO_VEHICLE; /* Anna gets out, so the car is free */
    Lan::frames(3);
    CHECK(!isTriangleHidden());
}

/* --- Talking --- */

TEST(showsWhatOthersWrite) {
    start();
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(200.0F));
    Lan::frames(5);
    xl_event event = {.kind = XL_EVENT_CHAT, .player = static_cast<uint8_t>(anna)};
    std::strcpy(event.text, "hi <b>all</b>");
    Lan::tell(event);
    Lan::frames(2);
    CHECK(test::shows("Anna: "));
    CHECK(test::shows("hi &lt;b&gt;all&lt;/b&gt;"));
    Lan::frames(400);
    CHECK(!test::shows("Anna: "));
}

/* --- The world --- */

TEST(streetsAreEmptyWhileOnline) {
    start("traffic_density=100\n");
    Lan::frames(3);
    CHECK_EQUAL(streetLimit, noStreetLimit);
    Lan::join();
    Lan::frames(3);
    CHECK_EQUAL(streetLimit, 0);
    Lan::status.state = online::State::Offline;
    Lan::frames(3);
    CHECK_EQUAL(streetLimit, noStreetLimit);
}

TEST(followsTheWeatherOfTheLeader) {
    start();
    using Set = test::Recorded<natives::weatherSet>;
    using Clear = test::Recorded<natives::weatherClear>;
    Set::use();
    Clear::use();
    test::putRest(needs<World::timeNeeds>);
    static int32_t clock[3];
    clock[0] = 9;
    test::put(addresses::clock, clock);
    using SetTime = test::Recorded<natives::timeSet>;
    SetTime::use();
    Lan::join();
    Lan::status.leader = 3;
    Lan::status.worldNumber = 1;
    Lan::status.world = {.time = 20 * 3600, .weather = static_cast<uint32_t>(Weather::Rain)};
    Lan::frames(3);
    CHECK_EQUAL(Set::count, 1);
    CHECK_EQUAL(SetTime::count, 1);
    CHECK_EQUAL(SetTime::args[0].i, 20);
    Lan::status.state = online::State::Offline;
    Lan::frames(3);
    CHECK_EQUAL(Clear::count, 1);
}

/* --- What nobody should send --- */

TEST(nobodySitsWhereThereIsNoSeat) {
    start();
    Lan::join();
    Street::addModel(redCar);
    const int32_t anna = Lan::add("Anna", beside(10.0F));
    Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(10.0F), redCar);
    xl_player_state &state = Lan::view.players[anna].state;
    state.vehicle = 0x201;
    Lan::frames(60);
    const Vehicle car = lan::cars.find(0x201);
    for (const int8_t seat : {int8_t{-128}, int8_t{-2}, int8_t{15}, int8_t{127}}) {
        state.seat = seat;
        Lan::frames(25);
        CHECK(!car.isSeatFree(seat));
        for (int32_t slot = 0; slot < Street::next; slot++) {
            CHECK(!Street::isIn(Street::person(slot), car, seat));
        }
    }
}

TEST(onlyVehiclesAreMade) {
    start();
    Lan::join();
    Street::addModel(Lan::human);
    Lan::addCar(0x201, 1, beside(10.0F), Lan::human);
    Lan::frames(60);
    CHECK_EQUAL(Street::carModels.size(), 1U);
    CHECK_EQUAL(Street::carModels[0], static_cast<uint64_t>(VehicleModel::Akane));
}

TEST(onlyKnownAnimationsAreLoaded) {
    start();
    using Load = test::Recorded<menu::natives::animationLoad>;
    test::putRest(needs<clipNeeds>);
    Load::use();
    Lan::join();
    const int32_t anna = Lan::add("Anna", beside(8.0F));
    Lan::frames(40);
    xl_event event = {.kind = XL_EVENT_ANIMATION, .player = static_cast<uint8_t>(anna)};
    event.animation = {.file = 0x12345678, .clip = 1, .is_loop = 1};
    Lan::tell(event);
    Lan::frames(30);
    CHECK_EQUAL(Load::count, 0);
    const Clip clip = Clip::of(clipGroups[0].entries[0]);
    event.animation = {.file = clip.file, .clip = clip.name, .is_loop = 1};
    Lan::tell(event);
    Lan::frames(30);
    CHECK_EQUAL(Load::args[0].u, clip.file);
    CHECK(Load::count > 20);
    Lan::frames(400); /* it never comes */
    const int32_t before = Load::count;
    Lan::frames(30);
    CHECK_EQUAL(Load::count, before);
}

TEST(strangeWeatherIsIgnored) {
    start();
    using Set = test::Recorded<natives::weatherSet>;
    Set::use();
    test::putRest(needs<World::timeNeeds, World::weatherNeeds>);
    Lan::join();
    Lan::status.leader = 3;
    Lan::status.worldNumber = 1;
    Lan::status.world = {.time = 20 * 3600, .weather = 0x12345678};
    Lan::frames(3);
    CHECK_EQUAL(Set::count, 0);
}

/* --- Whose car it is --- */

TEST(theCarsOfThisGameStay) {
    start();
    Lan::join();
    const Vehicle car = Street::addCar(beside(3.0F));
    Street::sit(Player::current(), car, seats::driver);
    Lan::frames(3);
    Lan::box().given[0] = {.serial = Lan::box().own[0].value.serial, .id = 0x105};
    const int32_t anna = Lan::add("Anna", beside(3.0F));
    const int32_t place = Lan::addCar(0x105, Lan::me, beside(3.0F), car.model());
    Lan::frames(3);
    Street::getOut(Player::current());
    Lan::view.vehicles[place].owner = static_cast<uint8_t>(anna);
    Lan::frames(3);
    CHECK(lan::cars.isOthers(car));
    CHECK(Lan::bodyOf(car).isInvincible);
    Lan::view.vehicles[place] = {}; /* she leaves with it */
    Lan::frames(3);
    CHECK(!lan::cars.isOthers(car));
    CHECK(!Street::isGone(car));
    CHECK(!Lan::bodyOf(car).isInvincible);
}

/* Whoever had it leaves, or gives it to this player, with the lights, the horn and the siren on. */
TEST(nothingStaysSwitchedOn) {
    static std::map<std::string, int32_t> is;
    for (const bool isGiven : {false, true}) {
        start();
        is.clear();
        test::put(menu::natives::vehicleSetLights, +[](NativeContext *context) { is["lights"] = context->args[2].i; });
        test::put(menu::natives::vehicleSiren, +[](NativeContext *context) { is["siren"] = context->args[2].i & 1; });
        test::put(menu::natives::vehicleHonk, +[](NativeContext * /*context*/) { is["horn"] = 1; });
        test::put(menu::natives::vehicleStopHonking, +[](NativeContext * /*context*/) { is["horn"] = 0; });
        Lan::join();
        Street::addModel(redCar);
        const int32_t anna = Lan::add("Anna", beside(3.0F));
        const int32_t place = Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(3.0F), redCar);
        Lan::view.vehicles[place].state.flags = XL_ENGINE | XL_LIGHTS | XL_SIREN | XL_HORN;
        Lan::frames(60);
        CHECK(is["lights"] != 0 && is["siren"] == 1 && is["horn"] == 1);
        if (isGiven) {
            Lan::view.vehicles[place].owner = Lan::me;
        } else {
            Lan::view.vehicles[place] = {};
        }
        Lan::frames(3);
        CHECK(is["lights"] == 0 && is["siren"] == 0 && is["horn"] == 0);
    }
}

TEST(theCarsMadeHereGoWithTheGame) {
    start();
    Lan::join();
    Street::addModel(redCar);
    const int32_t anna = Lan::add("Anna", beside(3.0F));
    const int32_t place = Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(3.0F), redCar);
    Lan::frames(60);
    const Vehicle car = lan::cars.find(0x201);
    CHECK(static_cast<bool>(car));
    Street::sit(Player::current(), car, seats::driver); /* she lets this player have it */
    Lan::view.vehicles[place].owner = Lan::me;
    Lan::frames(5);
    CHECK(!lan::cars.isOthers(car));
    CHECK_EQUAL(lan::cars.idOf(car), 0x201);

    Lan::status.state = online::State::Offline; /* not with the player in it */
    Lan::frames(3);
    CHECK(!Street::isGone(car));
    Lan::view.vehicles[place] = {};
    Lan::join();
    Lan::frames(3);
    CHECK(Lan::box().own[0].value.version != 0);
    Street::getOut(Player::current());
    Lan::frames(3);
    Lan::status.state = online::State::Offline;
    Lan::frames(3);
    CHECK(Street::isGone(car));
}

TEST(carsGetTheirControlsBack) {
    start();
    static std::map<uint64_t, bool> has;
    has.clear();
    test::put(
        menu::natives::vehicleOwnInputs,
        +[](NativeContext *context) { has[context->args[0].u] = (context->args[2].u & 1U) != 0; });
    test::putRest(needs<menu::natives::vehicleSetInput>);
    Lan::join();
    const Vehicle car = Street::addCar(beside(3.0F));
    Street::sit(Player::current(), car, seats::driver);
    Lan::frames(3);
    Lan::box().given[0] = {.serial = Lan::box().own[0].value.serial, .id = 0x105};
    Street::getOut(Player::current());
    const int32_t anna = Lan::add("Anna", beside(3.0F));
    Lan::addCar(0x105, static_cast<uint8_t>(anna), beside(3.0F), car.model());
    Lan::view.players[anna].state.vehicle = 0x105;
    Lan::view.players[anna].state.seat = XL_DRIVER;
    Lan::frames(90);
    CHECK(has[car.handle().lo]);
    Lan::status.state = online::State::Offline;
    Lan::frames(3);
    CHECK(!has[car.handle().lo]);
    CHECK(!Street::isGone(car));
}

TEST(wrecksHurtNobodyByThemselves) {
    start();
    using Explode = test::Recorded<natives::vehicleExplode>;
    Explode::use();
    Lan::join();
    Lan::status.isPvp = false;
    Street::addModel(redCar);
    const int32_t anna = Lan::add("Anna", beside(9.0F));
    Lan::frames(40);
    const int32_t place = Lan::addCar(0x201, static_cast<uint8_t>(anna), beside(6.0F), redCar);
    Lan::frames(60);
    const Vehicle car = lan::cars.find(0x201);
    xl_vehicle_state &state = Lan::view.vehicles[place].state;
    state.flags = XL_WRECKED;
    Lan::frames(10);
    CHECK_EQUAL(Explode::count, 0); /* the player stands beside it */
    state.position.x += 40.0F;
    Lan::frames(10);
    CHECK_EQUAL(Explode::count, 1);
    state.flags = XL_ENGINE; /* it was repaired */
    Lan::frames(200);
    CHECK(Street::isGone(car));
    CHECK(static_cast<bool>(lan::cars.find(0x201)));
    CHECK_EQUAL(Street::carModels.size(), 2U);
    CHECK_EQUAL(Explode::count, 1);
}

/* One that the menu did not make is not the menu's to take away. */
TEST(wrecksOfThisGameStay) {
    start();
    test::Recorded<natives::vehicleExplode>::use();
    Lan::join();
    Street::addModel(redCar);
    const int32_t anna = Lan::add("Anna", beside(9.0F));
    Lan::frames(40);
    const Vehicle car = Street::addCar(beside(3.0F));
    Street::sit(Player::current(), car, seats::driver);
    Lan::frames(3);
    Lan::box().given[0] = {.serial = Lan::box().own[0].value.serial, .id = 0x105};
    Street::getOut(Player::current());
    const int32_t place = Lan::addCar(0x105, static_cast<uint8_t>(anna), beside(3.0F), redCar);
    Lan::frames(3);
    CHECK(lan::cars.isOthers(car));
    Lan::view.vehicles[place].state.flags = XL_WRECKED;
    Lan::view.vehicles[place].state.position.x += 40.0F;
    Lan::frames(10);
    Lan::view.vehicles[place].state.flags = XL_ENGINE;
    Lan::frames(200);
    CHECK(!Street::isGone(car));
    CHECK(!lan::cars.isOthers(car));
    CHECK(static_cast<bool>(lan::cars.find(0x105)));
}

/* --- The end --- */

TEST(takesEverybodyAway) {
    start();
    Lan::join();
    Street::addModel(redCar);
    for (int32_t i = 0; i < 6; i++) {
        Lan::add("Somebody", beside(5.0F + static_cast<float>(i)));
    }
    Lan::frames(200);
    CHECK_EQUAL(Street::next, 6);
    for (int32_t i = 0; i < 6; i++) {
        Lan::addCar(static_cast<uint16_t>(0x201 + i), 1, beside(20.0F + static_cast<float>(i * 5)), redCar);
    }
    Lan::frames(200);
    CHECK_EQUAL(Street::next, 12);
    Lan::status.state = online::State::Offline;
    Lan::status.reason = XL_CLOSED;
    Lan::frames(3);
    for (int32_t slot = 0; slot < Street::next; slot++) {
        CHECK(Street::isGone(Street::person(slot)));
    }
    CHECK(test::shows("The host has ended the game."));
}

/* Everything at once for two minutes: nobody is lost, and nothing is made twice. */
TEST(manyPlayersForAWhile) {
    start("online_shown=31\n");
    Lan::join(true);
    Street::addModel(redCar);
    constexpr int32_t people = 15;
    int32_t players[people];
    for (int32_t i = 0; i < people; i++) {
        char name[16];
        TextWriter(name).append("Player ", i);
        players[i] = Lan::add(name, beside(4.0F + static_cast<float>(i * 3)));
        if (i % 3 == 0) {
            const auto id = static_cast<uint16_t>(((players[i] + 1) << 8) | 1);
            Lan::addCar(id, static_cast<uint8_t>(players[i]), beside(4.0F + static_cast<float>(i * 3)), redCar);
            Lan::view.players[players[i]].state.vehicle = id;
            Lan::view.players[players[i]].state.seat = XL_DRIVER;
        }
    }
    Lan::frames(900);
    const int32_t made = Street::next;
    CHECK_EQUAL(made, people + 5);
    for (int32_t i = 0; i < 3600; i++) {
        const float angle = static_cast<float>(i) * 0.01F;
        for (int32_t j = 0; j < people; j++) {
            xl_player_state &state = Lan::view.players[players[j]].state;
            const float speed = j % 3 == 0 ? 12.0F : 1.0F + static_cast<float>(j % 5);
            state.velocity = {std::cos(angle + static_cast<float>(j)) * speed,
                              std::sin(angle + static_cast<float>(j)) * speed, 0.0F};
            state.heading = withinTurn(angle + static_cast<float>(j) - (pi / 2.0F));
            if (i % 400 == j * 7 && j % 3 != 0) {
                state.flags = XL_SWIMMING;
            } else if (i % 400 == (j * 7) + 50) {
                state.flags = 0;
            }
        }
        for (online::VehicleNow &car : Lan::view.vehicles) {
            if (car.id != XL_NO_VEHICLE) {
                const int32_t owner = car.owner;
                car.state.velocity = Lan::view.players[owner].state.velocity;
                const float turn = Lan::view.players[owner].state.heading;
                car.state.rotation = {0.0F, 0.0F, std::sin(turn / 2.0F), std::cos(turn / 2.0F)};
            }
        }
        Lan::frame();
    }
    CHECK_EQUAL(Street::next, made);
    CHECK(Lan::moves < 200);
}
