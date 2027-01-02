#include "online/players.hpp"

#include "common/map_mark.hpp"
#include "common/screen_box.hpp"
#include "ol/box.hpp"
#include "online/chat.hpp"
#include "online/looks.hpp"
#include "online/rules.hpp"
#include "online/together.hpp"
#include "online/voice.hpp"

using namespace ol;

namespace lan {

int32_t mostShown;
int32_t mostStory;
bool showsNames;
bool showsMarks;

namespace {

constexpr uint32_t noInfo = 0xffffffff;

struct Other {
    Puppet puppet;
    MapMark mark;
    online::PlayerInfo info;
    uint32_t seenInfo = noInfo;
    uint64_t model = 0;      /* of the puppet */
    uint8_t wornLook = 0;    /* the version of the look it wears, or 0 */
    uint8_t refusedLook = 0; /* the model of this one did not work */
    bool isShown = false;
    bool isMuted = false;
    uint32_t waitsFrom = 0; /* when it was tried the last time */
    uint32_t hereFrom = 0;
};

Other others[XL_MOST_PLAYERS];
Dresser dresser;
int32_t beingMade = -1; /* for which player, or -1 */
uint64_t beingMadeModel;

bool isStory(uint64_t model) {
    return model == hashOf("player_story000_00") || model == hashOf("player_story000_01");
}

int32_t storyCount(int32_t except) {
    int32_t found = 0;
    for (int32_t i = 0; i < count(others); i++) {
        found += i != except && others[i].puppet && isStory(others[i].model) ? 1 : 0;
    }
    return found;
}

/* The game has trouble with many of the main characters at once, so the rest get somebody from the street. */
uint64_t modelFor(int32_t player) {
    constexpr uint32_t mostTries = 20;
    const Other &other = others[player];
    const uint64_t own = other.info.look.model;
    const bool isRefused = other.refusedLook != 0 && other.refusedLook == other.info.lookVersion;
    if (!isRefused && isPerson(own) && (!isStory(own) || storyCount(player) < mostStory)) {
        return own;
    }
    for (uint32_t tries = 0; tries < mostTries; tries++) {
        const uint64_t model = standInFor(other.info.name, tries);
        if (isModelInGame(model)) {
            return model;
        }
    }
    return own;
}

void removePuppet(Other &other) {
    other.puppet.remove();
    other.mark.hide();
    other.wornLook = 0;
    other.model = 0;
}

/* Reads who they are, when that is new. */
void followInfo(Other &other, int32_t player, const online::PlayerNow &now) {
    static online::PlayerInfo info; /* too large for the stack of a script */
    if (now.info == other.seenInfo || !online::playerInfo(player, info)) {
        return; /* or in the next frame */
    }
    if (other.seenInfo == noInfo) {
        other.hereFrom = tickNumber();
    }
    other.seenInfo = now.info;
    const bool isSomebodyElse = !sameText(info.name, other.info.name);
    if (isSomebodyElse || info.look.model != other.info.look.model) {
        other.waitsFrom = 0;
        removePuppet(other);
    }
    other.isMuted = other.isMuted && !isSomebodyElse;
    other.info = info;
}

/* Only the nearest ones get somebody in this game. */
void chooseShown(const Player &player) {
    constexpr uint32_t between = 15;
    constexpr float reach = 280.0F; /* metres */
    constexpr float more = 1.15F;   /* for one who is there already, so that they do not come and go */
    if (!isTick(between)) {
        return;
    }
    const online::View &view = online::view();
    const Vec3 here = player.position();
    float away[XL_MOST_PLAYERS];
    for (int32_t i = 0; i < count(others); i++) {
        const online::PlayerNow &now = view.players[i];
        const bool canShow = now.isHere && now.hasState && (now.state.flags & XL_HIDDEN) == 0;
        const float distance = canShow ? vectorOf(now.state.position).distance(here) : reach * 2.0F;
        away[i] = others[i].isShown ? distance / more : distance;
    }
    for (int32_t i = 0; i < count(others); i++) {
        int32_t nearer = 0;
        for (int32_t j = 0; j < count(others); j++) {
            nearer += away[j] < away[i] || (away[j] == away[i] && j < i) ? 1 : 0;
        }
        others[i].isShown = away[i] < reach && nearer < mostShown;
    }
}

void made(const Person &person) {
    const int32_t player = beingMade;
    beingMade = -1;
    if (player < 0 || !online::view().players[player].isHere) {
        person.remove();
        return;
    }
    Other &other = others[player];
    other.waitsFrom = tickNumber();
    if (person) {
        other.model = beingMadeModel;
        other.puppet.start(person);
    } else if (beingMadeModel == other.info.look.model) {
        other.refusedLook = other.info.lookVersion;
    }
}

void makeOne() {
    constexpr uint32_t patience = 60; /* frames until it is tried again */
    const online::View &view = online::view();
    if (beingMade >= 0) {
        return;
    }
    for (int32_t i = 0; i < count(others); i++) {
        Other &other = others[i];
        const online::PlayerNow &now = view.players[i];
        /* Their look comes a moment after them, and then nobody has to be made twice. Some menus have none to tell. */
        const bool isKnown =
            other.seenInfo == now.info && (other.info.lookVersion != 0 || tickNumber() - other.hereFrom > patience);
        const bool isWaiting = other.waitsFrom != 0 && tickNumber() - other.waitsFrom < patience;
        if (!other.isShown || !now.hasState || !isKnown || other.puppet || isWaiting) {
            continue;
        }
        const xl_player_state &state = now.state;
        other.waitsFrom = tickNumber();
        beingMadeModel = modelFor(i);
        beingMade = i;
        const bool isStarted = requestPerson({.model = beingMadeModel,
                                              .position = vectorOf(state.position),
                                              .forward = {.x = -sin(state.heading), .y = cos(state.heading)}},
                                             made);
        if (!isStarted) {
            beingMade = -1;
        }
        return;
    }
}

void dress(Other &other) {
    if (!other.puppet || other.wornLook == other.info.lookVersion || dresser.isBusy()) {
        return;
    }
    if (other.model != other.info.look.model) {
        other.wornLook = other.info.lookVersion; /* only somebody from the street */
    } else if (dresser.start(other.puppet.person(), other.info.look)) {
        other.wornLook = other.info.lookVersion;
    }
}

/* --- Names and marks --- */

/* Returns false when there is nothing to show. */
bool showSaid(int32_t player, const ScreenPoint &point) {
    constexpr int32_t size = 28;
    constexpr uint32_t white = 0xf2f4f8;
    constexpr float width = 1100.0F;
    constexpr float above = 98.0F;
    const char *const text = saidBy(player);
    if (*text == '\0') {
        return false;
    }
    const TextSpan spans[] = {{.text = text, .size = size, .color = white, .font = TextFont::Regular}};
    showOverlayText({.x = (point.x * stageWidth) - (width / 2.0F),
                     .y = (point.y * stageHeight) - above,
                     .width = width,
                     .height = 50.0F,
                     .align = Align::Center},
                    spans);
    return true;
}

/* Returns whether they say something. */
bool showName(const Other &other, int32_t player, const xl_player_state &state, bool hasRoom) {
    constexpr Vec3 above = {.z = 1.15F};
    constexpr float width = 900.0F;
    constexpr int32_t size = 30;
    constexpr uint32_t gray = 0xa8adba;
    constexpr uint32_t green = 0x8ef0a6;
    const Vec3 head = other.puppet ? other.puppet.person().position() : vectorOf(state.position);
    ScreenPoint point;
    if (!findPoint(head + above, point)) {
        return false;
    }
    const Role &role = roleOf(player);
    const bool isPaused = (state.flags & XL_PAUSED) != 0;
    const TextSpan spans[] = {
        {.text = other.info.name, .size = size, .color = colorOfPlayer(player), .font = TextFont::Bold},
        {.text = role.job != XL_JOB_NONE ? "  " : "", .size = size - 6, .color = gray},
        {.text = nameOfJob(role.job), .size = size - 6, .color = colorOfJob(role.job), .font = TextFont::Bold},
        {.text = role.isCuffed ? "  (cuffed)" : "", .size = size - 6, .color = gray},
        {.text = isTalking(player) ? " )))" : "", .size = size, .color = green, .font = TextFont::Bold},
        {.text = isPaused ? "  (paused)" : "", .size = size - 6, .color = gray},
    };
    const TextBox box = {.x = (point.x * stageWidth) - (width / 2.0F),
                         .y = (point.y * stageHeight) - 50.0F,
                         .width = width,
                         .height = 60.0F,
                         .align = Align::Center};
    showOverlayText(box, spans);
    return hasRoom && showSaid(player, point);
}

void showNames(const Player &player) {
    constexpr float usual = 90.0F; /* metres */
    constexpr float near = 12.0F;
    constexpr int32_t most = 9; /* the screen has room for few texts */
    const float reach = ruleNow(XL_RULE_NAMES) == 0 ? usual : near;
    const online::View &view = online::view();
    const Vec3 here = player.position();
    bool isDone[XL_MOST_PLAYERS] = {};
    constexpr int32_t mostSaid = 2;
    int32_t saidCount = 0;
    for (int32_t shown = 0; shown < most; shown++) {
        int32_t nearest = -1;
        float distance = reach;
        for (int32_t i = 0; i < count(others); i++) {
            const online::PlayerNow &now = view.players[i];
            const float away = vectorOf(now.state.position).distance(here);
            if (now.hasState && !isDone[i] && (now.state.flags & XL_HIDDEN) == 0 && away < distance) {
                nearest = i;
                distance = away;
            }
        }
        if (nearest < 0) {
            return;
        }
        isDone[nearest] = true;
        const bool isSaid = showName(others[nearest], nearest, view.players[nearest].state, saidCount < mostSaid);
        saidCount += isSaid ? 1 : 0;
    }
}

void updateMark(Other &other, const online::PlayerNow &now) {
    const bool isOn = showsMarks && ruleNow(XL_RULE_MARKS) == 0 && now.hasState && (now.state.flags & XL_HIDDEN) == 0;
    if (isOn && areKnown(needs<mapMarkNeeds>)) {
        other.mark.show(vectorOf(now.state.position));
    } else {
        other.mark.hide();
    }
}

/* Somebody far away is small on the screen, so a few frames less for them are not seen. */
bool isTheirTurn(int32_t player, const xl_player_state &state, const Player &own) {
    constexpr float middle = 80.0F; /* metres */
    constexpr float far = 160.0F;
    const float away = vectorOf(state.position).distance(own.position());
    const uint32_t every = away < middle ? 1 : away < far ? 2 : 3;
    return (tickNumber() + static_cast<uint32_t>(player)) % every == 0;
}

/* What this player did to them. Several shots go together. */
void tellHit(Puppet &puppet, int32_t player, const Player &own) {
    constexpr int32_t whole = 100;
    const int32_t percent = puppet.takeDamage(own);
    if (percent > 0) {
        const Weapon weapon = areKnown(needs<Inventory::weaponNeeds>) ? own.inventory().currentWeapon() : Weapon::None;
        online::hit(player, clamp(percent, 1, whole), static_cast<uint32_t>(weapon));
    }
}

} // namespace

void updatePlayers(const Player &player) {
    constexpr uint32_t betweenMarks = 3;
    const online::View &view = online::view();
    for (int32_t i = 0; i < count(others); i++) {
        Other &other = others[i];
        const online::PlayerNow &now = view.players[i];
        if (!now.isHere) {
            if (other.seenInfo != noInfo) {
                removePuppet(other);
                other = {};
            }
            continue;
        }
        followInfo(other, i, now);
    }
    chooseShown(player);
    makeOne();
    for (int32_t i = 0; i < count(others); i++) {
        Other &other = others[i];
        const online::PlayerNow &now = view.players[i];
        if (!now.isHere) {
            continue;
        }
        if (other.puppet && (!other.isShown || !now.hasState)) {
            other.puppet.remove();
            other.wornLook = 0;
            other.model = 0;
        }
        if (other.puppet) {
            dress(other);
            tellHit(other.puppet, i, player);
            if (isTheirTurn(i, now.state, player)) {
                other.puppet.update(now.state, roleOf(i));
            }
        } else if (other.model != 0) { /* the game took them away */
            other.puppet.forget();
            other.wornLook = 0;
            other.model = 0;
        }
        if (isTick(betweenMarks)) {
            updateMark(other, now);
        }
    }
    dresser.update();
    constexpr uint16_t noNames = 2;
    if (showsNames && ruleNow(XL_RULE_NAMES) != noNames && areKnown(needs<screenBoxNeeds>)) {
        showNames(player);
    }
}

void stopPlayers() {
    for (Other &other : others) {
        removePuppet(other);
        other = {};
    }
    dresser.stop();
    beingMade = -1;
}

void forgetPlayers() {
    for (Other &other : others) {
        other.puppet.forget();
        other.wornLook = 0;
        other.model = 0;
        other.waitsFrom = 0;
    }
    dresser.stop();
    beingMade = -1;
}

void animatePlayer(int32_t player, const xl_animation &animation) {
    if (player >= 0 && player < count(others)) {
        others[player].puppet.animate(animation);
    }
}

const char *nameOfPlayer(int32_t player) {
    return player >= 0 && player < count(others) ? others[player].info.name : "";
}

const char *menuOfPlayer(int32_t player) {
    return player >= 0 && player < count(others) ? others[player].info.menu : "";
}

bool isMuted(int32_t player) {
    return player >= 0 && player < count(others) && others[player].isMuted;
}

void mute(int32_t player, bool on) {
    if (player >= 0 && player < count(others)) {
        others[player].isMuted = on;
    }
}

uint32_t colorOfPlayer(int32_t player) {
    constexpr uint32_t colors[] = {
        0x7fd6ff, 0xffb36b, 0x8ef0a6, 0xff8fc0, 0xd7b3ff, 0xffe36e, 0x6ff0e0, 0xff9a8f,
    };
    return colors[static_cast<uint32_t>(player) % static_cast<uint32_t>(count(colors))];
}

} // namespace lan
