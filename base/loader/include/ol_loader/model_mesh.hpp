#pragma once

#include <cstdint>
#include <string>

namespace ol::loader {

/* What the triangles of a car file are like. They come in pieces of up to 128. */
struct MeshReport {
    bool isKnown = false; /* whether all of them were found in the file */
    int32_t pieces = 0;
    int32_t wrong = 0; /* pieces that this console can not draw. The game crashes with them */
};

/* Reads the triangles of a .pft file that is not packed. */
MeshReport lookAtMesh(const std::string &path);

} // namespace ol::loader
