#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "core/online_box.hpp"
#include "ol_loader/process.hpp"
#include "ol_loader/voice.hpp"
#include "xyralink/xl_bots.h"
#include "xyralink/xl_router.h"
#include "xyralink/xl_socket.h"

namespace ol::loader {

/* What the program that sent this file has written into it, or nothing. */
online::Invite inviteInFile();
/* Writes the same into another one of these files, for a newer version that goes on in place of this one. */
void giveInviteTo(std::string &file);

/* Plays with others for the core, through the OnlineBox in the game. */
class Online {
  public:
    /* The box must be in memory that is shared with the game. `menu` is the name others see. The router is looked for
     * in the usual places, unless there are others. */
    Online(const Process &process, uint64_t box, std::string menu, uint16_t port = XL_PORT,
           const online::Invite &invite = {}, const xl_router_places *places = nullptr);
    ~Online();
    Online(const Online &) = delete;
    Online &operator=(const Online &) = delete;

    /* Every 10 ms. */
    void poll() { poll(xl_clock()); }

    /* Then every moment counts. */
    [[nodiscard]] bool isPlaying() const { return client_->status != XL_OFFLINE; }

    /* The same, with the time in milliseconds from somewhere else. */
    void poll(uint64_t now);

  private:
    /* What only the host needs. */
    struct Hosted {
        xl_server server;
        xl_bots bots;
    };

    /* One of the player's own vehicles. */
    struct Own {
        uint32_t version = 0;
        uint32_t serial = 0;
        uint16_t id = XL_NO_VEHICLE;
        bool isWaiting = false; /* for room in the game */
        uint64_t movedAt = 0;
        uint64_t triedAt = 0;
    };

    static void sendAsPlayer(void *context, const xl_address *to, const uint8_t *bytes, size_t size);
    static void sendAsHost(void *context, const xl_address *to, const uint8_t *bytes, size_t size);
    static void happened(void *context, const xl_event *event);

    void followClock();
    void obey(const OnlineBox::Order &order);
    void host(const OnlineBox::Order &order);
    void join(const xl_address &address, const OnlineBox::Order &order);
    void leave();
    void close();
    void fail(const char *problem);
    void openWay();
    void followRouter();
    void showWay(online::Status &status) const;

    void startSearch();
    void search();
    void add(const xl_game &game);

    void receive();
    void tellMe();
    void tellLook();
    void tellVehicles();
    void tellVehicle(int32_t place);
    void showStatus();
    void showView();

    OnlineBox *box_;
    Voice voice_;
    std::string menu_;
    uint16_t port_;
    uint64_t now_ = 0;

    /* The clock of the core, compared with ours. */
    uint64_t coreClock_ = 0;
    uint64_t coreClockAt_ = 0;      /* when it was seen to go on */
    int64_t nextAhead_ = INT64_MIN; /* the largest one since aheadSince_ */
    uint64_t aheadSince_ = 0;
    int64_t coreAhead_ = 0; /* microseconds */

    std::unique_ptr<xl_client> client_ = std::make_unique<xl_client>();
    std::unique_ptr<Hosted> hosted_;
    std::unique_ptr<xl_router> router_ = std::make_unique<xl_router>();
    std::unique_ptr<xl_router_places> places_; /* or the usual ones */
    std::string password_;                     /* of the hosted game */
    std::string madePassword_;
    xl_router_state wayBefore_ = XL_ROUTER_OFF;
    xl_socket socket_ = {};
    const char *problem_ = "";
    uint32_t worldNumber_ = 0;

    uint64_t meAt_ = 0;
    uint32_t lookTurn_ = 0;
    std::array<Own, XL_OWN_VEHICLES> own_;
    uint16_t ridden_ = XL_NO_VEHICLE; /* the one that this player sits in */
    xl_address ownPlace_ = {};        /* of this console in its network */
    uint64_t placeAskedAt_ = 0;
    std::unique_ptr<OnlineBox::OwnVehicle> ownCopy_ = std::make_unique<OnlineBox::OwnVehicle>();

    xl_socket searcher_ = {};
    uint32_t searchToken_ = 0;
    uint64_t searchStart_ = 0;
    uint64_t searchAsked_ = 0;
    uint32_t endings_ = 0;
    std::vector<xl_address> asked_;     /* where this search asks too */
    std::vector<xl_address> nextAsked_; /* and the next one */
    std::unique_ptr<OnlineBox::Found> found_ = std::make_unique<OnlineBox::Found>();

    std::array<bool, XL_MOST_PLAYERS> isPlayerNew_ = {};
    std::array<uint8_t, XL_MOST_PLAYERS> lookShown_ = {};
    std::array<uint32_t, XL_MOST_VEHICLES> buildShown_ = {};
    std::unique_ptr<OnlineBox::TimedView> view_ = std::make_unique<OnlineBox::TimedView>();
    std::unique_ptr<online::VehicleInfo> vehicleCopy_ = std::make_unique<online::VehicleInfo>();
};

} // namespace ol::loader
