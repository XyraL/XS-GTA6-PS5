#pragma once

#include "core/guarded.hpp"
#include "core/music_box.hpp"
#include "ol/online.hpp"

namespace ol {

/*
 * Only the game may use the microphone, so two small threads in it carry the sound: one from the microphone into
 * `heard`, and one from `mixed` to the speakers. The loader does everything else. Each field is written by one side.
 */
struct VoiceBox {
    static constexpr uint32_t heardSize = 8192;  /* half a second at 16 kHz */
    static constexpr uint32_t mixedSize = 16384; /* a third of a second at 48 kHz */
    static constexpr int32_t mostTries = 10;

    /* Of the console, for the threads. The loader looks for them, in this order. */
    enum Function : int32_t {
        CreateThread,
        DetachThread,
        SetPriority,
        Sleep,
        LoadLibrary,
        LibraryFolder,
        FirstUser,
        StartSpeakers,
        OpenSpeakers,
        Play,
        CloseSpeakers,
        OpenMicrophone,
        Hear,
        CloseMicrophone,
        MicrophoneState,
        functionCount,
    };

    /* One way to open the microphone, and what the console said to it. */
    struct Try {
        int32_t user;
        uint32_t type;
        uint32_t rate;
        int32_t answer;
    };

    struct Talking {
        float level;      /* of the microphone, 0 to 1 */
        uint32_t players; /* a bit for each one who is heard right now */
        uint32_t isSending;
    };

    /* From the menu. */
    Guarded<online::VoiceOptions> options;

    /* From the threads. */
    uint32_t microphone; /* online::Device */
    uint32_t speakers;   /* the same */
    int32_t microphoneProblem;
    int32_t speakersProblem;
    int32_t libraryAnswer; /* to loading the one for the microphone */
    uint32_t searches;     /* goes up when the functions should be looked for again */
    uint32_t tryCount;
    Try tries[mostTries];
    uint32_t framesPlayed; /* these counts rise forever */
    uint32_t samplesHeard;
    int16_t heard[heardSize];

    /* From the loader. */
    uint64_t functions[functionCount]; /* 0 for one that is missing */
    uint32_t searchesDone;
    uint32_t framesMixed;
    Guarded<Talking> talking;
    SoundFrame mixed[mixedSize];
};

template <typename T> T loadShared(const T &place) {
    T value;
    __atomic_load(&place, &value, __ATOMIC_ACQUIRE);
    return value;
}

template <typename T> void storeShared(T &place, T value) {
    __atomic_store(&place, &value, __ATOMIC_RELEASE);
}

} // namespace ol
