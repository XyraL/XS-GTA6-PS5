#include "core/voice.hpp"

#include "core/atomic.hpp"
#include "core/host.hpp"
#include "core/voice_box.hpp"
#include "ol/game.hpp"
#include "ol/online.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

using online::Device;

constexpr uint32_t blockSize = 256; /* of one turn of both devices */
constexpr uint32_t voiceRate = 16000;
constexpr uint32_t speakerRate = 48000;
constexpr int32_t everyUser = 0xff;

VoiceBox *box() {
    return host() && host()->shared ? &host()->shared->online.voice : nullptr;
}

template <typename Call> Call *functionOf(const VoiceBox &voice, VoiceBox::Function which) {
    return reinterpret_cast<Call *>(loadShared(voice.functions[which]));
}

using SleepCall = int32_t(uint32_t microseconds);

void show(uint32_t &place, Device state) {
    storeShared(place, static_cast<uint32_t>(state));
}

Device stateOf(const uint32_t &place) {
    return static_cast<Device>(loadShared(place));
}

/* The frames of the game say what the menu wants. Without any, such as after another menu was sent, it is over. */
Atomic<bool> wantsSpeakers;
Atomic<bool> wantsMicrophone;
Atomic<uint64_t> lastFrameAt;

bool isWanted(const Atomic<bool> &wants) {
    constexpr uint64_t patience = 4'000'000; /* microseconds */
    return wants.load() && clockMicroseconds() - lastFrameAt.load() < patience;
}

/* --- The thread of the speakers -------------------------------------------------------------- */

void takeMixed(VoiceBox &voice, SoundFrame (&block)[blockSize]) {
    const uint32_t from = voice.framesPlayed;
    const auto ready = static_cast<int32_t>(loadShared(voice.framesMixed) - from);
    const auto size = static_cast<uint32_t>(clamp<int32_t>(ready, 0, static_cast<int32_t>(blockSize)));
    for (uint32_t i = 0; i < blockSize; i++) {
        block[i] = i < size ? voice.mixed[(from + i) % VoiceBox::mixedSize] : SoundFrame{};
    }
    storeShared(voice.framesPlayed, from + size);
}

void *playVoices(void *context) {
    constexpr int32_t mainSpeakers = 0;
    constexpr uint32_t twoChannels = 1;
    constexpr int32_t mostErrors = 200;
    constexpr uint32_t shortWhile = 5000;
    VoiceBox &voice = *static_cast<VoiceBox *>(context);
    auto *const sleep = functionOf<SleepCall>(voice, VoiceBox::Sleep);
    auto *const play = functionOf<int32_t(int32_t port, const void *samples)>(voice, VoiceBox::Play);
    if (auto *const start = functionOf<int32_t()>(voice, VoiceBox::StartSpeakers)) {
        start(); /* the game has done it already, most likely */
    }
    const int32_t port = functionOf<int32_t(int32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t)>(
        voice, VoiceBox::OpenSpeakers)(everyUser, mainSpeakers, 0, blockSize, speakerRate, twoChannels);
    storeShared(voice.speakersProblem, port < 0 ? port : 0);
    if (port < 0) {
        show(voice.speakers, Device::Failed);
        return nullptr;
    }
    show(voice.speakers, Device::Works);
    alignas(64) SoundFrame blocks[2][blockSize];
    int32_t errors = 0;
    for (uint32_t turn = 0; isWanted(wantsSpeakers) && errors < mostErrors; turn ^= 1U) {
        takeMixed(voice, blocks[turn]);
        if (play(port, blocks[turn]) < 0) { /* it did not wait then */
            errors++;
            sleep(shortWhile);
        } else {
            errors = 0;
        }
    }
    play(port, nullptr); /* waits until the last block is out */
    functionOf<int32_t(int32_t)>(voice, VoiceBox::CloseSpeakers)(port);
    show(voice.speakers, errors < mostErrors ? Device::Off : Device::Failed);
    return nullptr;
}

/* --- The thread of the microphone ------------------------------------------------------------ */

/* Most games have not loaded the library for it. Returns whether its functions are known. */
bool findMicrophone(VoiceBox &voice) {
    constexpr uint32_t shortWhile = 20'000;
    constexpr int32_t mostWaits = 250;
    if (loadShared(voice.functions[VoiceBox::OpenMicrophone]) != 0) {
        return true;
    }
    auto *const load = functionOf<int32_t(const char *, size_t, const void *, uint32_t, void *, int32_t *)>(
        voice, VoiceBox::LoadLibrary);
    auto *const folder = functionOf<const char *()>(voice, VoiceBox::LibraryFolder);
    auto *const sleep = functionOf<SleepCall>(voice, VoiceBox::Sleep);
    if (!load) {
        return false;
    }
    const char *const word = folder ? folder() : nullptr;
    int32_t answer = -1;
    if (word) {
        char path[128];
        TextWriter(path).append("/", word, "/common/lib/libSceAudioIn.sprx");
        answer = load(path, 0, nullptr, 0, nullptr, nullptr);
    }
    if (answer < 0) {
        answer = load("/system/common/lib/libSceAudioIn.sprx", 0, nullptr, 0, nullptr, nullptr);
    }
    storeShared(voice.libraryAnswer, answer);
    if (answer < 0) {
        return false;
    }
    storeShared(voice.searches, voice.searches + 1);
    for (int32_t i = 0; i < mostWaits && loadShared(voice.searchesDone) != voice.searches; i++) {
        sleep(shortWhile);
    }
    return loadShared(voice.functions[VoiceBox::OpenMicrophone]) != 0;
}

struct Opened {
    int32_t port;
    uint32_t rate;
};

/* Which ways a game may use is not written down anywhere, so this tries them from the best on. */
Opened openMicrophone(VoiceBox &voice) {
    constexpr uint32_t forVoices = 0;
    constexpr uint32_t forAll = 1;
    constexpr uint32_t forCommands = 5;
    constexpr uint32_t oneChannel = 0;
    constexpr struct {
        uint32_t type;
        uint32_t rate;
    } ways[] = {{forVoices, voiceRate},
                {forAll, voiceRate},
                {forVoices, speakerRate},
                {forAll, speakerRate},
                {forCommands, voiceRate}};
    static_assert(count(ways) * 2 == VoiceBox::mostTries);
    auto *const open =
        functionOf<int32_t(int32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(voice, VoiceBox::OpenMicrophone);
    int32_t user = everyUser;
    if (auto *const first = functionOf<int32_t(int32_t *)>(voice, VoiceBox::FirstUser); first && first(&user) < 0) {
        user = everyUser;
    }
    storeShared(voice.tryCount, 0U);
    for (int32_t round = 0; round < 2; round++) {
        for (const auto &way : ways) {
            const int32_t port = open(user, way.type, 0, blockSize, way.rate, oneChannel);
            voice.tries[voice.tryCount] = {.user = user, .type = way.type, .rate = way.rate, .answer = port};
            storeShared(voice.tryCount, voice.tryCount + 1);
            if (port > 0) {
                return {.port = port, .rate = way.rate};
            }
        }
        if (user == everyUser) {
            break;
        }
        user = everyUser;
    }
    return {.port = voice.tries[0].answer, .rate = 0};
}

void putHeard(VoiceBox &voice, const int16_t (&block)[blockSize], uint32_t rate) {
    static int32_t sum; /* of the samples that make the next one. Only one thread hears */
    static uint32_t summed;
    const uint32_t many = rate / voiceRate;
    uint32_t at = voice.samplesHeard;
    for (const int16_t sample : block) {
        sum += sample;
        if (++summed >= many) {
            voice.heard[at++ % VoiceBox::heardSize] = static_cast<int16_t>(sum / static_cast<int32_t>(summed));
            sum = 0;
            summed = 0;
        }
    }
    storeShared(voice.samplesHeard, at);
}

Device deviceOf(int32_t state) {
    constexpr int32_t notThere = 1;
    constexpr int32_t muted = 4;
    if (state < 0) {
        return Device::Works;
    }
    return (state & notThere) != 0 ? Device::Missing : (state & muted) != 0 ? Device::Silenced : Device::Works;
}

void *hearMicrophone(void *context) {
    constexpr int32_t mostErrors = 200;
    constexpr uint32_t shortWhile = 10'000;
    constexpr uint32_t betweenLooks = 64;
    VoiceBox &voice = *static_cast<VoiceBox *>(context);
    if (!findMicrophone(voice)) {
        storeShared(voice.microphoneProblem, voice.libraryAnswer < 0 ? voice.libraryAnswer : -1);
        show(voice.microphone, Device::Failed);
        return nullptr;
    }
    const Opened opened = openMicrophone(voice);
    storeShared(voice.microphoneProblem, opened.rate == 0 ? opened.port : 0);
    if (opened.rate == 0) {
        show(voice.microphone, Device::Failed);
        return nullptr;
    }
    auto *const sleep = functionOf<SleepCall>(voice, VoiceBox::Sleep);
    auto *const hear = functionOf<int32_t(int32_t port, void *samples)>(voice, VoiceBox::Hear);
    auto *const look = functionOf<int32_t(int32_t port)>(voice, VoiceBox::MicrophoneState);
    show(voice.microphone, Device::Works);
    alignas(64) int16_t block[blockSize] = {};
    int32_t errors = 0;
    for (uint32_t turn = 0; isWanted(wantsMicrophone) && errors < mostErrors; turn++) {
        const int32_t answer = hear(opened.port, block);
        if (answer < 0) {
            storeShared(voice.microphoneProblem, answer);
            errors++;
            sleep(shortWhile);
            continue;
        }
        errors = 0;
        putHeard(voice, block, opened.rate);
        if (look && turn % betweenLooks == 0) {
            show(voice.microphone, deviceOf(look(opened.port)));
        }
    }
    functionOf<int32_t(int32_t)>(voice, VoiceBox::CloseMicrophone)(opened.port);
    show(voice.microphone, errors < mostErrors ? Device::Off : Device::Failed);
    return nullptr;
}

/* --- On the thread of the scripts ------------------------------------------------------------ */

using Body = void *(void *);

bool startThread(VoiceBox &voice, Body *body, const char *name) {
    constexpr int32_t ahead = 400; /* of most threads of the game, as a late block is heard */
    auto *const create =
        functionOf<int32_t(void **thread, const void *options, Body *body, void *context, const char *name)>(
            voice, VoiceBox::CreateThread);
    void *thread = nullptr;
    if (!create || !functionOf<SleepCall>(voice, VoiceBox::Sleep) ||
        create(&thread, nullptr, body, &voice, name) != 0) {
        return false;
    }
    if (auto *const raise = functionOf<int32_t(void *, int32_t)>(voice, VoiceBox::SetPriority)) {
        raise(thread, ahead);
    }
    if (auto *const detach = functionOf<int32_t(void *)>(voice, VoiceBox::DetachThread)) {
        detach(thread);
    }
    return true;
}

bool hasAll(const VoiceBox &voice, VoiceBox::Function first, VoiceBox::Function last) {
    for (int32_t i = first; i <= last; i++) {
        if (loadShared(voice.functions[i]) == 0) {
            return false;
        }
    }
    return true;
}

/* A device that failed is tried again once it was switched off and on. */
void follow(VoiceBox &voice, uint32_t &device, bool isOn, bool isPossible, Body *body, const char *name) {
    const Device state = stateOf(device);
    if (!isOn) {
        if (state == Device::Failed) {
            show(device, Device::Off);
        }
    } else if (state == Device::Off) {
        show(device, Device::Starting);
        if (!isPossible || !startThread(voice, body, name)) {
            show(device, Device::Failed);
        }
    }
}

/* For the log, as this is different on each console. */
void tellTries(const VoiceBox &voice) {
    static Device before;
    const Device now = stateOf(voice.microphone);
    if (now == before || now == Device::Starting) {
        return;
    }
    const bool wasOpened = before == Device::Off;
    before = now;
    char line[128];
    if (wasOpened) {
        const auto tries = clamp<int32_t>(static_cast<int32_t>(loadShared(voice.tryCount)), 0, VoiceBox::mostTries);
        for (int32_t i = 0; i < tries; i++) {
            const VoiceBox::Try &one = voice.tries[i];
            TextWriter(line).append("voice: microphone type ", one.type, " at ", one.rate, " Hz for ",
                                    Hex{static_cast<uint32_t>(one.user)}, ": ", Hex{static_cast<uint32_t>(one.answer)});
            host()->shared->log(line);
        }
    }
    TextWriter(line).append("voice: microphone ", static_cast<uint32_t>(now), ", speakers ", loadShared(voice.speakers),
                            ", library ", Hex{static_cast<uint32_t>(loadShared(voice.libraryAnswer))}, ", problems ",
                            Hex{static_cast<uint32_t>(loadShared(voice.microphoneProblem))}, " ",
                            Hex{static_cast<uint32_t>(loadShared(voice.speakersProblem))});
    host()->shared->log(line);
}

} // namespace

void updateVoice() {
    VoiceBox *const voice = box();
    if (!voice) {
        return;
    }
    const online::VoiceOptions &options = voice->options.value; /* nobody else writes it */
    lastFrameAt.store(clockMicroseconds());
    wantsSpeakers.store(options.isOn);
    wantsMicrophone.store(options.isOn && options.hasMicrophone);
    if (options.isOn && loadShared(voice->searchesDone) == 0) {
        if (voice->searches == 0) {
            storeShared(voice->searches, 1U);
        }
        return; /* the loader looks for the functions first */
    }
    follow(*voice, voice->speakers, options.isOn, hasAll(*voice, VoiceBox::OpenSpeakers, VoiceBox::CloseSpeakers),
           playVoices, "VoiceOut");
    follow(*voice, voice->microphone, options.isOn && options.hasMicrophone, true, hearMicrophone, "VoiceIn");
    tellTries(*voice);
}

namespace online {

void setVoice(const VoiceOptions &options) {
    if (box()) {
        box()->options.write(options);
    }
}

VoiceNow voice() {
    static VoiceBox::Talking last;
    VoiceNow now;
    const VoiceBox *const from = box();
    if (!from) {
        return now;
    }
    VoiceBox::Talking talking;
    if (from->talking.read(talking)) {
        last = talking;
    }
    now.microphone = stateOf(from->microphone);
    now.speakers = stateOf(from->speakers);
    now.problem = loadShared(now.speakers == Device::Failed ? from->speakersProblem : from->microphoneProblem);
    if (now.speakers == Device::Works) {
        now.level = last.level;
        now.players = last.players;
        now.isSending = last.isSending != 0;
    }
    return now;
}

} // namespace online

} // namespace ol
