#pragma once

#include <cstdint>
#include <memory>

#include "core/voice_box.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

/* Makes pieces for the others out of what the microphone hears, and mixes their voices for the speakers. */
class Voice {
  public:
    /* The box must be in memory that is shared with the game. */
    Voice(const Process &process, VoiceBox *box);

    /* Every 10 ms, with the time in milliseconds, and the vehicle that this player sits in. */
    void poll(uint64_t now, xl_client &client, const online::View &view, uint16_t vehicle);

    /* A piece of somebody's voice. */
    void take(const xl_event &event);

    /* When somebody comes or goes. */
    void forget(int player);

  private:
    void findFunctions();
    void hear(xl_client &client);
    void place(const xl_client &client, const online::View &view, uint16_t vehicle);
    void mix();

    Process process_;
    VoiceBox *box_;
    online::VoiceOptions options_;
    std::unique_ptr<xl_mic> mic_ = std::make_unique<xl_mic>();
    std::unique_ptr<xl_mixer> mixer_ = std::make_unique<xl_mixer>();
    bool isOn_ = false;
    uint32_t samplesTaken_ = 0;
    uint16_t ownCount_ = 0;
    uint64_t sentAt_ = 0;
    uint64_t now_ = 0;
};

} // namespace ol::loader
