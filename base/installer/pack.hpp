#pragma once

#include <cstdint>
#include <string>
#include <string_view>

/*
 * The installer is one program for all scripts. base/tools/pack_scripts.py writes the scripts into this place in it, so
 * that nobody needs a compiler to share theirs.
 */

namespace ol::installer {

struct Pack {
    static constexpr uint32_t mostText = 0x48000;

    char magic[16]; /* "OL SCRIPT PACK 1", by which the tool finds the place */
    uint32_t count;
    uint32_t size; /* of the text */
    /* For each script its name with .lua and a zero, its size as 4 bytes, and what is in it. */
    char text[mostText];
};

struct Result {
    int32_t installed = 0; /* new ones, and those that were different before */
    int32_t same = 0;
    int32_t failed = 0;
    std::string names; /* of the scripts, for a message */
};

/* Whether this is the name of a script and nothing else, such as a way to another folder. */
bool isScriptName(std::string_view name);

/* Writes them into the folder, which has to be there. What is broken in the pack counts as failed. */
Result install(const Pack &pack, const std::string &folder);

} // namespace ol::installer
