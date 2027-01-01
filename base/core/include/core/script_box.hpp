#pragma once

#include "ol/types.hpp"

namespace ol {

/*
 * The scripts that the user put on the console, as only the loader can read files. The core asks for a reading of the
 * folder by raising `wanted`, and does not look at the rest until `list` is the same number. The loader never writes
 * at another time. When it sees that something in the folder is different, it only says so.
 */
struct ScriptBox {
    static constexpr int32_t mostScripts = 40;
    static constexpr int32_t nameSize = 48;
    static constexpr uint32_t mostText = 0x40000;  /* of one script */
    static constexpr uint32_t textSize = 0x100000; /* of all of them */

    enum class Problem : uint32_t { None, TooLarge, NoRoom, NotReadable };

    struct File {
        char name[nameSize]; /* without the ending */
        uint32_t start;
        uint32_t size;
        Problem problem;
    };

    uint32_t wanted;  /* by the core */
    uint32_t list;    /* the last reading that is done */
    uint32_t changes; /* goes up when the folder is not as it was at the last reading */
    uint32_t count;
    File files[mostScripts];
    char text[textSize];
};

} // namespace ol
