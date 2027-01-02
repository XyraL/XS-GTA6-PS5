#pragma once

#include "ol/types.hpp"
#include "xyralink/xl_code.h"
#include "xyralink/xl_together.h"
#include "xyralink/xl_voice.h"
#include "xyralink/xyralink.h"

/*
 * Playing with others in the same network, or over a server of somebody's own. The loader does the network part with
 * the XyraLink library, which explains the values. This only says what the player does and where the others are.
 */

namespace ol::online {

enum class State : uint8_t {
    NoLoader, /* it does not answer */
    Offline,
    Joining,
    Joined,
};

/* Whether friends from anywhere reach the game that this console hosts. */
enum class Way : uint8_t {
    None, /* only those in the same network */
    Asking,
    Open,      /* with the code in the status */
    NoNetwork, /* the rest says why not */
    NoAnswer,  /* from the router */
    Refused,   /* by the router */
    Shared,    /* this home has no address of its own on the internet */
};

struct Status {
    State state = State::Offline;
    xl_reason reason = XL_NO_REASON; /* why it is over, while offline */
    bool isHost = false;
    bool isPvp = false;
    bool isSearching = false; /* for games nearby */
    uint8_t me = XL_NOBODY;
    uint8_t leader = XL_NOBODY; /* whose time and weather count */
    uint8_t practicePlayers = 0;
    uint8_t level = XL_GUEST; /* an xl_level, of this player */
    uint16_t ping = 0;
    uint16_t rules[XL_RULES] = {}; /* what the host has set for everybody */
    char game[XL_NAME] = {};
    char address[22] = {};    /* of this console for others, or nothing when it has no network */
    char problem[64] = {};    /* or nothing */
    uint32_t worldNumber = 0; /* goes up with every change, 0 before the first one */
    uint32_t endings = 0;     /* goes up each time a game is over, or could not be joined */
    Way way = Way::None;
    char code[XL_CODE] = {};                  /* that friends type to join, while the way is open */
    char madePassword[XL_CODE_PASSWORD] = {}; /* when the host gave none and friends from anywhere may join */
    xl_world world = {};
};

/* Where somebody is in this frame. */
struct PlayerNow {
    bool isHere = false; /* in the game, also when nothing is known yet */
    bool hasState = false;
    uint8_t level = XL_GUEST; /* an xl_level */
    uint16_t ping = 0;
    uint32_t info = 0; /* another number when the PlayerInfo is another one */
    xl_player_state state = {};
};

struct PlayerInfo {
    char name[XL_NAME] = {};
    char menu[XL_NAME] = {};
    uint8_t lookVersion = 0; /* 0 while the look is not known */
    xl_look look = {};
};

struct VehicleNow {
    uint16_t id = XL_NO_VEHICLE;
    uint8_t owner = XL_NOBODY;
    bool hasState = false;
    uint32_t info = 0;
    xl_vehicle_state state = {};
};

struct VehicleInfo {
    uint8_t buildVersion = 0;
    xl_build build = {};
};

struct View {
    PlayerNow players[XL_MOST_PLAYERS];
    VehicleNow vehicles[XL_MOST_VEHICLES];
};

/* A game to join right away, which the program that sent this file has put into it. */
struct Invite {
    char address[22] = {}; /* or nothing */
    char password[XL_PASSWORD] = {};
};

const Status &status();

/* Returns false when there is none. */
bool invite(Invite &out);

/* Of this frame. Empty while offline. */
const View &view();

/* These return false when it cannot be read in this frame. */
bool playerInfo(int32_t player, PlayerInfo &out);
bool vehicleInfo(int32_t place, VehicleInfo &out);

/* What others play nearby, while and after searching. */
List<const xl_game> games();

/* They are done a moment later, and status() tells how it went. */
struct HostOptions {
    const char *game = "";
    const char *password = "";
    const char *name = ""; /* of the player */
    int32_t mostPlayers = XL_MOST_PLAYERS;
    bool isPvp = true;
    bool isForAll = false; /* asks the router to let friends from anywhere in */
};
void host(const HostOptions &options);
void join(const xl_address &address, const char *password, const char *name);
void leave();
void openWay(); /* as the host: the same as isForAll, later or once more */
void search();
/* The next search asks there too, for a server that is not in the same network. */
void ask(const xl_address &address);
void setPvp(bool on);                        /* as the host */
void setPracticePlayers(int32_t count);      /* as the host */
void kick(int32_t player);                   /* as the host */
void setAdminPassword(const char *password); /* as the host: those who know it can change the game. Empty for none */
/* See xl_command in the library. The host ignores what this player may not do. `player` is -1 for all. */
void command(xl_command what, int32_t player = -1, uint32_t number = 0, const char *text = "");
void setRule(xl_rule rule, uint16_t value);

void chat(const char *text);
/* `percent` of full health. */
void hit(int32_t player, int32_t percent, uint32_t weapon);
void animate(const xl_animation &animation);
/* To the player that it is for, or to everybody when it is for nobody. Others get it as an XL_EVENT_CUSTOM, which
 * xl_read_together() understands. */
void together(const xl_together &what);
/* The same, but everybody gets to know it. */
void togetherForAll(const xl_together &what);
void setWorld(const xl_world &world); /* counts only from the leader */

void setLook(const xl_look &look);
void setState(const xl_player_state &state);

/* The vehicles that this player moves. Each has a place from 0 on. */
inline constexpr int32_t mostVehicles = XL_OWN_VEHICLES;

/* Shares a vehicle, or tells that it looks different now. */
void shareVehicle(int32_t place, const xl_build &build);
/* Takes over one that somebody else has shared and that now belongs to this player. */
void adoptVehicle(int32_t place, uint16_t id);
void moveVehicle(int32_t place, const xl_vehicle_state &state);
void dropVehicle(int32_t place);
/* Takes one that belongs to this player out of the game, without having taken it over. */
void removeVehicle(uint16_t id);
/* XL_NO_VEHICLE until the host knows it. */
uint16_t vehicleId(int32_t place);

/* What happened since the last time, one after the other. */
bool nextEvent(xl_event &out);

/* --- Voices --- */

enum class Device : uint8_t {
    Off,
    Starting,
    Works,
    Missing,  /* there is no microphone */
    Silenced, /* with the button on the controller */
    Failed,   /* the console did not let the menu use it */
};

struct VoiceOptions {
    bool isOn = false; /* hears the others, also without a microphone */
    bool hasMicrophone = true;
    xl_talk talk = XL_TALK_LOUD;
    bool isByRadio = false; /* what is said now */
    bool hearsSelf = false; /* to try it out */
    uint8_t channel = 0;    /* of the radio, or 0 for none */
    int32_t volume = 100;   /* of the others, in percent */
    uint32_t muted = 0;     /* a bit for each player */
    xl_vector ears = {};    /* and where they look on the map */
    float lookX = 0.0F;
    float lookY = 1.0F;
};

struct VoiceNow {
    Device microphone = Device::Off;
    Device speakers = Device::Off;
    bool isSending = false;
    float level = 0.0F;   /* of the microphone, up to 1 */
    uint32_t players = 0; /* a bit for each one who is heard right now */
    int32_t problem = 0;  /* what the console said when something failed */
};

/* In each frame. It also works without a game, for trying it out. */
void setVoice(const VoiceOptions &options);
VoiceNow voice();

} // namespace ol::online
