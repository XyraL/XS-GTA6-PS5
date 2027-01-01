#pragma once

#include "ol/types.hpp"

namespace ol {

/*
 * Models that the user puts on the console as files, and what only the loader can do for them. The core fills in what
 * it wants and raises `asked`. The loader answers, and then makes `done` the same number. In between, the core does not
 * touch what is above the line below.
 */
struct ModelBox {
    enum class Act : uint32_t {
        None,
        List,     /* the files there, and in the room what was remembered last */
        Check,    /* whether the game's functions are where they should be */
        Mount,    /* lets the game see the files */
        Look,     /* whether the console can draw the set with that `number` */
        Remember, /* the text in the room, for the next time the game runs */
        Save,     /* the bytes in the room, as a part of a file of the game */
    };
    enum class Answer : uint32_t { Done, NotPossible };
    enum class Kind : uint8_t { Car, Clothes };
    enum class Problem : uint8_t {
        None,
        FileMissing,
        NotReadable,
        NoModel,       /* it does not start like one */
        OtherPlatform, /* made for the PC or another console */
        OtherVersion,
        Packed,
        WrongSize, /* most likely cut off on its way to the console */
        TooLarge,
        PathTooLong,
        NameNotPossible,
    };
    enum class Startup : uint32_t { Unknown, Nothing, Wanted };

    static constexpr int32_t mostSets = 400;
    static constexpr int32_t filesInSet = 3;
    static constexpr int32_t pathSize = 256;
    static constexpr int32_t longestPath = 250;
    static constexpr int32_t packSize = 48;
    static constexpr int32_t modelSize = 64;
    static constexpr uint32_t roomSize = 0x40000;

    /* The name of the pack for those that were saved from the game itself. */
    static constexpr const char *savedPack = "saved from the game";

    /* The words are those at the start of the file. */
    struct File {
        char path[pathSize]; /* empty for none */
        uint32_t flags;
        uint32_t system;
        uint32_t graphics;
        uint32_t unused;
        uint64_t size;
        int64_t changed; /* when, in seconds */
    };

    /* The files that belong to one model: of a car the one for far away, _mid and _hi, and of clothes .pdr and
     * +hi.pdd. */
    struct Set {
        Kind kind;
        Problem problem;
        uint8_t problemFile;
        uint8_t unused;
        char pack[packSize]; /* the folder it is in, or empty */
        char model[modelSize];
        File files[filesInSet];
    };

    uint32_t asked; /* by the core */
    uint32_t done;
    Act act;
    Answer answer;
    char reason[128]; /* when it is not possible */
    char name[96];    /* of the file to save, with its ending */
    uint64_t start;   /* where in that file the bytes go */
    uint64_t total;   /* how many it gets in all */
    uint32_t size;    /* the bytes in the room */
    int32_t count;    /* sets */
    int32_t number;   /* of the set to look at */
    Set sets[mostSets];
    alignas(16) uint8_t room[roomSize];

    /* ---- */

    Startup startup;              /* whether something was on the last time. Written once by the loader */
    uint8_t isUsed[mostSets];     /* by the game. Written by the core */
    uint8_t wasTouched[mostSets]; /* files that changed while they are in use. Written by the loader */
};

} // namespace ol
