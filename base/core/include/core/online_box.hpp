#pragma once

#include "core/guarded.hpp"
#include "core/voice_box.hpp"
#include "ol/online.hpp"

namespace ol {

/* Between the core and the loader, which has the network. Nobody waits for the other one. */
struct OnlineBox {
    enum class Act : uint32_t {
        None,
        Host,
        Join,
        Leave,
        Search,
        Pvp,      /* number */
        Practice, /* number */
        Kick,     /* player */
        Chat,     /* text */
        Hit,      /* player, number, other */
        Animate,  /* animation */
        World,    /* number, other */
        Remove,   /* number: a vehicle */
        Ask,      /* address: for the next search */
        Open,     /* as the host: asks the router to let friends from anywhere in */
        Admins,   /* as the host: password */
        Command,  /* player, number: an xl_command, other: its number, text */
        Together, /* together */
    };

    struct Order {
        Act act;
        int32_t player;
        uint32_t number;
        uint32_t other;
        bool isForAll; /* to host: the same as Open right after it */
        xl_address address;
        xl_animation animation;
        xl_together together;
        char name[XL_NAME];
        char password[XL_PASSWORD];
        char text[XL_TEXT];
    };

    struct Me {
        uint64_t time; /* in microseconds of the core's clock */
        xl_player_state state;
    };

    struct OwnVehicle {
        uint32_t version; /* goes up when another one is here, and when the build is another one. 0 for none */
        uint32_t serial;  /* goes up for another vehicle */
        uint16_t adopted; /* the id of one that was there before, or XL_NO_VEHICLE */
        xl_build build;
    };

    struct Move {
        uint64_t time;
        uint32_t serial;
        xl_vehicle_state state;
    };

    struct Given {
        uint32_t serial;
        uint32_t id;
    };

    struct Found {
        int32_t count;
        xl_game games[16];
    };

    struct TimedView {
        uint64_t time = 0; /* in microseconds of the core's clock */
        online::View view;
    };

    /* From the core. */
    uint64_t clock; /* its own, in microseconds, in every frame */
    Lane<Order, 32> orders;
    Guarded<Me> me;
    Guarded<xl_look> look;
    Guarded<OwnVehicle> own[XL_OWN_VEHICLES];
    Guarded<Move> moves[XL_OWN_VEHICLES];

    /* From the loader. */
    uint32_t beat; /* goes up as long as it is there */
    Guarded<online::Status> status;
    Guarded<Found> found;
    Guarded<online::Invite> invite; /* written once, before the game runs the core */
    Guarded<TimedView> view;
    Guarded<online::PlayerInfo> players[XL_MOST_PLAYERS];
    Guarded<online::VehicleInfo> vehicles[XL_MOST_VEHICLES];
    Given given[XL_OWN_VEHICLES];
    Lane<xl_event, 64> events;

    VoiceBox voice;
};

} // namespace ol
