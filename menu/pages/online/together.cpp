#include "online/together.hpp"

#include "common/map_mark.hpp"
#include "online/axes.hpp"
#include "online/chat.hpp"
#include "online/players.hpp"
#include "online/rules.hpp"
#include "weapon/carried.hpp"

using namespace ol;

namespace lan {

int32_t job;

const char *const jobNames[] = {"None",         "Police",    "Medic",    "Firefighter", "Mechanic", "Taxi driver",
                                "Truck driver", "Tow truck", "Reporter", "Lawyer",      "Security", nullptr};
static_assert(count(jobNames) == XL_JOBS + 1, "a name for each job");

namespace {

constexpr uint32_t jobColors[] = {0xa8adba, 0x6fa8ff, 0xff7f8f, 0xff8a4c, 0xffb36b, 0xffe36e,
                                  0xc7b299, 0xf7c948, 0x8ef0a6, 0xd7b3ff, 0x9fb4c8};
static_assert(count(jobColors) == XL_JOBS, "a color for each job");

constexpr float ownReach = XL_TOGETHER_REACH - 2.0F; /* metres, as the other game sees us a bit elsewhere */
constexpr int32_t forAsLongAsItTakes = -1;

Role roles[XL_MOST_PLAYERS];

uint32_t tellsAt; /* 0 for no need */
bool isJobTold;

/* --- What this player does --- */

bool isHoldingHands;
bool isInCuffs;
bool hasHandsUp; /* as the switch on the page says */
uint32_t handsUpAt;

void tell(xl_deed deed, bool isOn, uint32_t number = 0, const Vec3 &place = {}) {
    online::togetherForAll({.deed = static_cast<uint8_t>(deed),
                            .player = XL_NOBODY,
                            .is_on = static_cast<uint8_t>(isOn ? 1 : 0),
                            .number = number,
                            .place = packed(place)});
}

bool isPlaying() {
    return online::status().state == online::State::Joined;
}

void lowerHands(const Player &player, bool stopsPlayer) {
    hasHandsUp = false;
    if (!isHoldingHands) {
        return;
    }
    isHoldingHands = false;
    if (stopsPlayer) {
        player.stop();
    }
    tell(XL_DEED_HANDS, false);
}

void followHands(const Player &player) {
    constexpr uint32_t soonest = 20; /* frames, as the stick may still be moved */
    constexpr int32_t pushed = 60;   /* of 128 */
    const bool isFree = player.isAlive() && !player.vehicle();
    if (!hasHandsUp || !isFree) {
        lowerHands(player, player.isAlive());
        return;
    }
    if (!isHoldingHands) {
        isHoldingHands = true;
        handsUpAt = tickNumber();
        menu::natives::pedHandsUp.call(player, forAsLongAsItTakes, Handle{}, forAsLongAsItTakes, 0);
        tell(XL_DEED_HANDS, true);
        return;
    }
    const Stick stick = padInput().leftStick;
    const bool wantsToGo = stick.x > pushed || stick.x < -pushed || stick.y > pushed || stick.y < -pushed;
    if (wantsToGo && tickNumber() - handsUpAt > soonest) {
        lowerHands(player, true);
    }
}

void putInCuffs(const Player &player, bool on) {
    menu::natives::pedHandcuffs.call(player, on, false);
    if (!on && menu::natives::pedUncuff.isKnown()) {
        menu::natives::pedUncuff.call(player);
    }
    if (areKnown(needs<menu::natives::pedForbidWeapons, menu::natives::pedAllowWeapons>)) {
        if (on) {
            menu::natives::pedForbidWeapons.call(player, 0, 0);
        } else {
            menu::natives::pedAllowWeapons.call(player, 0);
        }
    }
}

void setCuffed(const Player &player, bool on) {
    if (isInCuffs == on) {
        return;
    }
    isInCuffs = on;
    if (menu::natives::pedHandcuffs.isKnown()) {
        putInCuffs(player, on);
    }
    tell(XL_DEED_CUFFED, on);
}

/* The game gives the weapons back now and then. */
void stayCuffed(const Player &player) {
    constexpr uint32_t between = 45; /* frames */
    if (!isInCuffs) {
        return;
    }
    if (!player.isAlive()) {
        setCuffed(player, false);
    } else if (isTick(between) && menu::natives::pedForbidWeapons.isKnown()) {
        menu::natives::pedForbidWeapons.call(player, 0, 0);
    }
}

/* --- The place to meet --- */

struct Meeting {
    bool isOn = false;
    int32_t by = -1; /* a player, or -1 for this one */
    Vec3 place;
    MapMark mark;
};

Meeting meeting;

void endMeeting() {
    meeting.mark.hide();
    meeting = {};
}

void callEverybody() {
    if (!isPlaying()) {
        showHelp("Join a game first.");
        return;
    }
    meeting.isOn = true;
    meeting.by = -1;
    meeting.place = Player::current().position();
    tell(XL_DEED_MEET, true, 0, meeting.place);
    showHelp("The others see this place on their map now.");
}

void goToMeeting() {
    if (!meeting.isOn) {
        showHelp("Nobody has picked a place yet.");
        return;
    }
    constexpr Vec3 above = {.z = 1.0F};
    Player::teleport(meeting.place + above);
}

void takeOffMap() {
    if (meeting.isOn && meeting.by < 0 && isPlaying()) {
        tell(XL_DEED_MEET, false);
    }
    endMeeting();
}

void writeMeeting(TextWriter &out) {
    if (!meeting.isOn) {
        out.append("None");
        return;
    }
    const auto away = static_cast<int32_t>(meeting.place.distance(Player::current().position()));
    out.append(meeting.by < 0 ? "Yours" : nameOfPlayer(meeting.by), ", ", away, " m away");
}

void takeMeeting(const Player &player, int32_t from, const xl_together &what) {
    constexpr uint32_t shortest = 150; /* frames between two notes */
    static uint32_t notedAt;
    if (what.is_on == 0) {
        if (meeting.isOn && meeting.by == from) {
            endMeeting();
        }
        return;
    }
    meeting.isOn = true;
    meeting.by = from;
    meeting.place = vectorOf(what.place);
    if (notedAt == 0 || tickNumber() - notedAt > shortest) {
        notedAt = tickNumber();
        char text[XL_TEXT];
        TextWriter(text).append("Meet me here, ", static_cast<int32_t>(meeting.place.distance(player.position())),
                                " m away. It is on your map.");
        addLine(nameOfPlayer(from), colorOfPlayer(from), text);
    }
}

/* --- What admins do to this player --- */

void note(int32_t from, const char *what) {
    char text[XL_NAME + 48];
    TextWriter(text).append(nameOfPlayer(from), what);
    addLine("", 0, text);
}

/* Only from an admin who stands beside them. The host of the game says who is one, so nobody can pretend to be. */
bool mayAct(const Player &player, int32_t from) {
    const online::PlayerNow &now = online::view().players[from];
    return now.level >= XL_ADMIN && player.isAlive() && now.hasState &&
           vectorOf(now.state.position).distance(player.position()) < static_cast<float>(XL_TOGETHER_REACH);
}

void takeGun(const Player &player, int32_t from, Weapon weapon) {
    constexpr uint32_t shortest = 60; /* frames between two of them */
    static uint32_t gotAt;
    const bool isTooSoon = gotAt != 0 && tickNumber() - gotAt < shortest;
    if (isTooSoon || ruleNow(XL_RULE_GUNS) != 0 || !isGun(weapon) || !areKnown(needs<Inventory::weaponNeeds>) ||
        player.inventory().hasWeapon(weapon)) {
        return;
    }
    gotAt = tickNumber();
    if (player.inventory().giveWeapon(weapon)) {
        note(from, " gave you a gun");
    }
}

void takeAct(const Player &player, int32_t from, const xl_together &what) {
    if (!mayAct(player, from)) {
        return;
    }
    switch (what.deed) {
    case XL_DEED_CUFF:
        if (isInCuffs != (what.is_on != 0)) {
            setCuffed(player, what.is_on != 0);
            note(from, what.is_on != 0 ? " put you in handcuffs" : " took the handcuffs off");
        }
        break;
    case XL_DEED_GIVE:
        takeGun(player, from, static_cast<Weapon>(what.number));
        break;
    default:
        break;
    }
}

/* --- What this player does to others, as an admin --- */

int32_t chosen; /* whose page is open */

/* Returns false when it can not be done, and says why. */
bool actOn(xl_deed deed, bool isOn, uint32_t number = 0) {
    const online::PlayerNow &now = online::view().players[chosen];
    const Player player = Player::current();
    if (!isAdmin()) {
        showHelp("Only the host and the admins can do that.");
        return false;
    }
    if (!now.isHere || !now.hasState || vectorOf(now.state.position).distance(player.position()) > ownReach) {
        showHelp("Go closer to them.");
        return false;
    }
    online::together({.deed = static_cast<uint8_t>(deed),
                      .player = static_cast<uint8_t>(chosen),
                      .is_on = static_cast<uint8_t>(isOn ? 1 : 0),
                      .number = number,
                      .place = {}});
    return true;
}

void cuffThem() {
    const bool on = !roles[chosen].isCuffed;
    if (actOn(XL_DEED_CUFF, on)) {
        showHelp(on ? "You put them in handcuffs." : "You took the handcuffs off.");
    }
}

void giveThem() {
    const Weapon weapon = Player::current().inventory().currentWeapon();
    if (!isGun(weapon)) {
        showHelp("Take a gun in your hand first.");
    } else if (actOn(XL_DEED_GIVE, true, static_cast<uint32_t>(weapon))) {
        showHelp("They get a gun like yours.");
    }
}

void writeRole(TextWriter &out) {
    const Role &role = roles[chosen];
    out.append(role.job == XL_JOB_NONE ? "None" : jobNames[role.job], role.isCuffed ? ", in handcuffs" : "",
               role.hasHandsUp ? ", hands up" : "");
}

constexpr Item actItems[] = {
    Info("Job", writeRole),
    Section("Beside them"), /* from here on only for admins */
    Action("Handcuffs on or off", cuffThem)
        .needs(needs<menu::natives::pedHandcuffs>)
        .about("They cannot use weapons then. Only the host and the admins can do this"),
    Action("Give them a gun like yours", giveThem).icon(icons::gun).needs(needs<Inventory::weaponNeeds>),
};

/* --- The pages --- */

void tellJob() {
    isJobTold = true;
    if (isPlaying()) {
        tell(XL_DEED_JOB, true, static_cast<uint32_t>(job));
    }
}

void breakFree() {
    if (isInCuffs) {
        setCuffed(Player::current(), false);
    } else {
        showHelp("You are not in handcuffs.");
    }
}

constexpr Item roleRows[] = {
    Choice("Your job", job, jobNames).onChange(tellJob).about("Others see it beside your name"),
    Toggle("Hands up", hasHandsUp)
        .needs(needs<menu::natives::pedHandsUp>)
        .about("Others see it too. Move to take them down"),
    Action("Get out of handcuffs", breakFree)
        .needs(needs<menu::natives::pedHandcuffs>)
        .about("Works at any time. Only the host and the admins can put you in them"),
    Section("In messages"),
    Info("What you do", [](TextWriter &out) { out.append("/me waves"); }),
    Info("What happens", [](TextWriter &out) { out.append("/do The engine smokes"); }),
};

constexpr Item meetingRows[] = {
    Info("Now", writeMeeting),
    Action("Meet me here", callEverybody).icon(icons::pin).about("Everybody gets a mark on the map, where you are now"),
    Action("Go there", goToMeeting).icon(icons::pin).needs(needs<Player::teleportNeeds>),
    Action("Take it off the map", takeOffMap).icon(icons::cross),
};

} // namespace

const Page rolePage = {.title = "Roleplay", .items = roleRows};
const Page meetingPage = {.title = "Meeting place", .items = meetingRows};

const Role &roleOf(int32_t player) {
    static constexpr Role nobody;
    return player >= 0 && player < count(roles) ? roles[player] : nobody;
}

const char *nameOfJob(int32_t number) {
    return number > XL_JOB_NONE && number < XL_JOBS ? jobNames[number] : "";
}

uint32_t colorOfJob(int32_t number) {
    return jobColors[number >= 0 && number < XL_JOBS ? number : 0];
}

List<const Item> roleItems() {
    return {actItems, isAdmin() ? count(actItems) : 1};
}

void openRole(int32_t player) {
    chosen = player;
}

bool takeTogether(const Player &player, const xl_event &event) {
    xl_together what;
    if (xl_read_together(&event, &what) == 0 || event.player >= XL_MOST_PLAYERS) {
        return false;
    }
    Role &role = roles[event.player];
    switch (what.deed) {
    case XL_DEED_JOB:
        role.job = static_cast<uint8_t>(what.number < XL_JOBS ? what.number : XL_JOB_NONE);
        break;
    case XL_DEED_HANDS:
        role.hasHandsUp = what.is_on != 0;
        break;
    case XL_DEED_CUFFED:
        role.isCuffed = what.is_on != 0;
        break;
    case XL_DEED_MEET:
        if (!isMuted(event.player)) {
            takeMeeting(player, event.player, what);
        }
        break;
    default:
        if (what.player == online::status().me) {
            takeAct(player, event.player, what);
        }
        break;
    }
    return true;
}

/* A moment later, and once for all who come together. */
void meetNewPlayer(int32_t player) {
    constexpr uint32_t later = 60; /* frames */
    if (player >= 0 && player < count(roles)) {
        roles[player] = {};
        if (meeting.isOn && meeting.by == player) {
            endMeeting();
        }
    }
    tellsAt = tickNumber() + later;
}

void updateTogether(const Player &player) {
    constexpr uint32_t betweenMarks = 30;
    if (tellsAt != 0 && tickNumber() >= tellsAt) {
        tellsAt = 0;
        if (job != XL_JOB_NONE || isJobTold) {
            tellJob();
        }
        if (isHoldingHands) {
            tell(XL_DEED_HANDS, true);
        }
        if (isInCuffs) {
            tell(XL_DEED_CUFFED, true);
        }
        if (meeting.isOn && meeting.by < 0) {
            tell(XL_DEED_MEET, true, 0, meeting.place);
        }
    }
    if (menu::natives::pedHandsUp.isKnown()) {
        followHands(player);
    }
    stayCuffed(player);
    if (meeting.isOn && isTick(betweenMarks) && areKnown(needs<mapMarkNeeds>)) {
        meeting.mark.show(meeting.place);
    }
}

void forgetTogether() {
    const Player player = Player::current();
    if (isInCuffs && player && menu::natives::pedHandcuffs.isKnown()) {
        putInCuffs(player, false);
    }
    if (isHoldingHands && player) {
        player.stop();
    }
    isInCuffs = false;
    isHoldingHands = false;
    hasHandsUp = false;
    isJobTold = false;
    tellsAt = 0;
    endMeeting();
    for (Role &role : roles) {
        role = {};
    }
}

} // namespace lan
