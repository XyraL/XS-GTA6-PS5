#pragma once

#include <array>
#include <atomic>
#include <compare>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "ol_loader/signature.hpp"

#include "ol/game.hpp"

/*
 * The user keeps one file. It looks for a newer version by itself, stores it on the console, and from then on only
 * starts the stored one. Without the internet nothing happens, and the file is used as it is.
 *
 * The website is asked without encryption, as the console can do that without help. So it is the signature that counts:
 * nothing is stored or started that the owner of the key has not signed.
 */
namespace ol::loader {

/* Such as 1.6.0. What comes after a - does not count. */
struct Version {
    std::array<int32_t, 3> parts = {};

    static std::optional<Version> from(std::string_view text);
    auto operator<=>(const Version &) const = default;
};

/* What the website says about the newest file. */
struct NewestFile {
    std::string version;
    size_t size = 0;
    std::array<uint8_t, 32> hash = {}; /* SHA-256 */
};

/* Nothing when it is not signed, or for another menu. */
std::optional<NewestFile> readNewest(std::string_view text, std::string_view name, const PublicKey &key);

struct UpdatePlaces {
    std::string name;    /* of the menu on the website */
    std::string version; /* of this file */
    std::string folder;  /* for the newer one */
    std::string host = "xyralscripts.dev";
    uint16_t port = 80;
    uint16_t loaderPort = 9021; /* of the ELF loader on this console */
    PublicKey key = {0xd9, 0xe1, 0x90, 0x06, 0xac, 0xd6, 0xd4, 0x88, 0x51, 0xc9, 0x3a, 0x67, 0xdd, 0xb8, 0x26, 0x5f,
                     0xa6, 0xe8, 0xb2, 0x70, 0xf7, 0xc0, 0xa1, 0x1b, 0x79, 0xe0, 0x28, 0x10, 0x9d, 0x6b, 0x7c, 0x08};
};

/* Whether the user lets the menu update itself, from the text of its settings. */
bool wantsUpdates(std::string_view settings);

/* How starting the stored version went. */
enum class NewerOne : uint8_t {
    None,    /* there is none */
    Started, /* and this program should end */
    Broken,  /* it did not work several times, so this file is used */
    Refused, /* nothing takes files on this console right now */
};

/* `letGo` is called right before the newer one starts, and has to free what only one of them may have. `prepare` may
 * change the file before. */
NewerOne startNewer(const UpdatePlaces &places, void (*prepare)(std::string &file), void (*letGo)());

/* For the newer one itself. Its loader runs, and waiting for the game says nothing about whether it works. What counts
 * is the half minute after it has gone into the game: when that ends badly three times, the file is used again. */
class Trial {
  public:
    explicit Trial(const UpdatePlaces &places);

    void goesIntoTheGame() const;
    void works() const;

  private:
    const UpdatePlaces *places_;
    int tries_; /* 0 when it came by itself */
};

/* Looks for a newer version, in a thread of its own. */
class Updater {
  public:
    explicit Updater(UpdatePlaces places);

    void start();

    [[nodiscard]] UpdateState state() const { return shared_->state.load(std::memory_order_acquire); }
    /* Once it is being loaded, or ready. */
    [[nodiscard]] const std::string &version() const { return shared_->version; }

  private:
    struct Shared {
        UpdatePlaces places;
        std::string version;
        std::atomic<UpdateState> state = UpdateState::Checking;
    };

    static void *run(void *given);
    static UpdateState look(Shared &shared);

    std::shared_ptr<Shared> shared_; /* the thread may still wait for an answer when this is over */
};

} // namespace ol::loader
