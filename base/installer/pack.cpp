#include "pack.hpp"

#include <algorithm>
#include <cstring>

#include "ol_loader/files.hpp"

namespace ol::installer {

bool isScriptName(std::string_view name) {
    constexpr std::string_view ending = ".lua";
    constexpr size_t longest = 64;
    const bool isPlain = std::ranges::none_of(name, [](char letter) {
        return letter == '/' || letter == '\\' || (static_cast<uint8_t>(letter) < ' ');
    });
    return isPlain && name.size() > ending.size() && name.size() <= longest && !name.starts_with('.') &&
           name.ends_with(ending);
}

Result install(const Pack &pack, const std::string &folder) {
    Result result;
    std::string_view rest(pack.text, std::min(pack.size, Pack::mostText));
    for (uint32_t i = 0; i < pack.count; i++) {
        const size_t end = rest.find('\0');
        uint32_t size = 0;
        if (end == std::string_view::npos || rest.size() - end - 1 < sizeof size) {
            result.failed++;
            break;
        }
        const std::string_view name = rest.substr(0, end);
        std::memcpy(&size, rest.data() + end + 1, sizeof size);
        rest.remove_prefix(end + 1 + sizeof size);
        if (size > rest.size() || !isScriptName(name)) {
            result.failed++;
            break;
        }
        const std::string_view text = rest.substr(0, size);
        rest.remove_prefix(size);

        const std::string path = folder + "/" + std::string(name);
        const std::optional<std::string> before = loader::readFile(path.c_str());
        if (before && *before == text) {
            result.same++;
        } else if (loader::replaceFile(path, text)) {
            result.installed++;
        } else {
            result.failed++;
            continue;
        }
        result.names += result.names.empty() ? "" : ", ";
        result.names += name.substr(0, name.size() - 4);
    }
    return result;
}

} // namespace ol::installer
