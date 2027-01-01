#pragma once

#include "ol/types.hpp"

namespace ol {

/* The scripts in the folder `files::scripts` on the console: all files there that end in .lua, sorted by name. What
 * they are good for is up to the menu, see lua.hpp. */
class ScriptFiles {
  public:
    enum class Problem : uint8_t { None, TooLarge, NoRoom, NotReadable };

    /* The largest one, in bytes. */
    static constexpr int32_t mostText = 0x40000;
    static constexpr int32_t most = 40;
    static constexpr int32_t nameSize = 48;

    /* Reads the folder, which takes a moment. Until then there are no scripts. */
    static void read();
    [[nodiscard]] static bool isReading();

    /* Whether something was added, changed or removed since the last reading. */
    [[nodiscard]] static bool haveChanged();

    [[nodiscard]] static int32_t count();

    /* Without the ending. */
    [[nodiscard]] static const char *name(int32_t script);

    /* What is in it, without a zero at the end. Empty after a problem. */
    [[nodiscard]] static List<const char> text(int32_t script);
    [[nodiscard]] static Problem problem(int32_t script);
};

} // namespace ol
