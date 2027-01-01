#pragma once

#include "ol/types.hpp"

namespace ol {

/*
 * Files that the user puts on the console or takes from there, as only the loader can reach them. The core fills in
 * what it wants and raises `asked`. The loader answers, and then makes `done` the same number. In between, the core
 * does not touch the rest.
 */
struct FileBox {
    enum class Folder : uint32_t { Xml, Mods, Looks };
    enum class Act : uint32_t { None, List, Read, Write };
    enum class Answer : uint32_t { Done, NotThere, NotAllowed, Failed };

    static constexpr uint32_t folderCount = 3;
    static constexpr uint32_t roomSize = 0x100000;
    static constexpr int32_t nameSize = 64;
    static constexpr int32_t mostListed = 128;

    struct Listed {
        char name[nameSize];
        uint32_t size;
    };

    uint32_t asked; /* by the core */
    uint32_t done;
    Folder folder;
    Act act;
    char name[nameSize]; /* with its ending */
    uint32_t start;      /* where in the file to read */
    uint32_t size;       /* the bytes in the room */
    uint32_t total;      /* the bytes in the whole file, or how many are listed */
    Answer answer;
    alignas(16) uint8_t room[roomSize];
};

} // namespace ol
