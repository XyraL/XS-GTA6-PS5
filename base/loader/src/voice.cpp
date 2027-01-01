#include "ol_loader/voice.hpp"

#include <array>
#include <iterator>

#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

struct FunctionName {
    const char *library; /* nullptr for the kernel's */
    const char *name;
};

constexpr const char *speakers = "libSceAudioOut.sprx";
constexpr const char *microphone = "libSceAudioIn.sprx";

/* In the order of VoiceBox::Function. */
constexpr FunctionName functionNames[] = {
    {nullptr, "scePthreadCreate"},
    {nullptr, "scePthreadDetach"},
    {nullptr, "scePthreadSetprio"},
    {nullptr, "sceKernelUsleep"},
    {nullptr, "sceKernelLoadStartModule"},
    {nullptr, "sceKernelGetFsSandboxRandomWord"},
    {"libSceUserService.sprx", "sceUserServiceGetInitialUser"},
    {speakers, "sceAudioOutInit"},
    {speakers, "sceAudioOutOpen"},
    {speakers, "sceAudioOutOutput"},
    {speakers, "sceAudioOutClose"},
    {microphone, "sceAudioInOpen"},
    {microphone, "sceAudioInInput"},
    {microphone, "sceAudioInClose"},
    {microphone, "sceAudioInGetSilentState"},
};
static_assert(std::size(functionNames) == VoiceBox::functionCount);

} // namespace

Voice::Voice(const Process &process, VoiceBox *box) : process_(process), box_(box) {
    xl_mic_start(mic_.get());
    xl_mixer_start(mixer_.get());
}

void Voice::findFunctions() {
    const uint32_t wanted = loadShared(box_->searches);
    if (wanted == box_->searchesDone) {
        return;
    }
    for (size_t i = 0; i < std::size(functionNames); i++) {
        const auto &[library, name] = functionNames[i];
        const uint64_t address =
            library ? process_.libraryFunction(library, name, nullptr) : process_.systemFunction(name);
        if (address == 0) {
            log("voice: ", name, " is not there");
        }
        storeShared(box_->functions[i], address);
    }
    /* All of them or none, so that the core has to ask for one only. */
    if (box_->functions[VoiceBox::Hear] == 0 || box_->functions[VoiceBox::CloseMicrophone] == 0) {
        storeShared(box_->functions[VoiceBox::OpenMicrophone], uint64_t{0});
    }
    storeShared(box_->searchesDone, wanted);
}

void Voice::take(const xl_event &event) {
    const bool isMuted = event.player < XL_MOST_PLAYERS && (options_.muted >> event.player & 1U) != 0;
    if (options_.isOn && !isMuted) {
        xl_mixer_take(mixer_.get(), event.player, event.other == XL_RADIO ? XL_RADIO : XL_NEAR,
                      static_cast<uint16_t>(event.number), event.bytes, event.size);
    }
}

void Voice::forget(int player) {
    xl_mixer_silence(mixer_.get(), player);
}

void Voice::hear(xl_client &client) {
    constexpr uint32_t mostBehind = 4 * XL_MIC_FRAME;
    const uint32_t heard = loadShared(box_->samplesHeard);
    if (heard - samplesTaken_ > mostBehind) { /* after a break, only what is new counts */
        samplesTaken_ = heard - XL_MIC_FRAME;
    }
    while (heard - samplesTaken_ >= XL_MIC_FRAME) {
        std::array<int16_t, XL_MIC_FRAME> samples;
        for (int16_t &sample : samples) {
            sample = box_->heard[samplesTaken_++ % VoiceBox::heardSize];
        }
        std::array<uint8_t, XL_VOICE_BYTES> piece;
        const size_t size = xl_mic_hear(mic_.get(), samples.data(), options_.talk, mixer_->level, piece.data());
        if (size == 0) {
            continue;
        }
        sentAt_ = now_;
        const xl_way way = options_.isByRadio ? XL_RADIO : XL_NEAR;
        xl_client_talk(&client, way, piece.data(), size);
        if (options_.hearsSelf) {
            xl_mixer_take(mixer_.get(), XL_YOURSELF, way, ownCount_, piece.data(), size);
        }
        ownCount_++;
    }
}

void Voice::place(const xl_client &client, const online::View &view, uint16_t vehicle) {
    constexpr float percent = 100.0F;
    const bool isJoined = client.status == XL_JOINED;
    mixer_->reach = static_cast<float>(client.rules[XL_RULE_VOICE]);
    mixer_->volume = static_cast<float>(options_.volume) / percent;
    xl_mixer_set_ears(mixer_.get(), &options_.ears, options_.lookX, options_.lookY);
    for (int i = 0; i < XL_MOST_PLAYERS; i++) {
        const online::PlayerNow &player = view.players[i];
        const bool isKnown = isJoined && player.isHere && player.hasState;
        const bool isTogether = isKnown && vehicle != XL_NO_VEHICLE && player.state.vehicle == vehicle;
        xl_mixer_place(mixer_.get(), i, isKnown ? &player.state.position : nullptr, isTogether ? 1 : 0);
        if (!isJoined || (options_.muted >> static_cast<uint32_t>(i) & 1U) != 0) {
            xl_mixer_silence(mixer_.get(), i);
        }
    }
}

/* Keeps a little ready, as this does not run at the same time each time. */
void Voice::mix() {
    constexpr int32_t ahead = 1920; /* 40 ms */
    constexpr int part = 240;
    uint32_t mixed = box_->framesMixed;
    const uint32_t played = loadShared(box_->framesPlayed);
    const auto ready = static_cast<int32_t>(mixed - played);
    if (ready < 0 || ready > static_cast<int32_t>(VoiceBox::mixedSize)) {
        mixed = played;
    }
    while (static_cast<int32_t>(mixed - played) < ahead) {
        std::array<int16_t, size_t{2} * part> samples;
        xl_mixer_fill(mixer_.get(), samples.data(), part);
        for (size_t i = 0; i < part; i++) {
            box_->mixed[mixed++ % VoiceBox::mixedSize] = {.left = samples[2 * i], .right = samples[(2 * i) + 1]};
        }
        storeShared(box_->framesMixed, mixed);
    }
}

void Voice::poll(uint64_t now, xl_client &client, const online::View &view, uint16_t vehicle) {
    constexpr uint64_t stays = 200; /* milliseconds, for a light that does not flicker */
    now_ = now;
    online::VoiceOptions next;
    if (box_->options.read(next)) {
        options_ = next;
    }
    findFunctions();
    xl_client_listen(&client, options_.isOn ? 1 : 0, options_.channel);
    if (options_.isOn != isOn_) {
        isOn_ = options_.isOn;
        xl_mic_start(mic_.get());
        xl_mixer_start(mixer_.get());
        samplesTaken_ = loadShared(box_->samplesHeard);
    }
    if (!isOn_) {
        return;
    }
    hear(client);
    place(client, view, vehicle);
    if (static_cast<online::Device>(loadShared(box_->speakers)) == online::Device::Works) {
        mix();
    }
    VoiceBox::Talking talking = {.level = mic_->level, .players = 0, .isSending = 0};
    talking.isSending = sentAt_ != 0 && now - sentAt_ < stays ? 1 : 0;
    for (int i = 0; i < XL_MOST_PLAYERS; i++) {
        talking.players |= xl_mixer_hears(mixer_.get(), i) ? 1U << static_cast<uint32_t>(i) : 0U;
    }
    box_->talking.write(talking);
}

} // namespace ol::loader
