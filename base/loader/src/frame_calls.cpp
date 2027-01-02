#include "ol_loader/frame_calls.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "ol_loader/log.hpp"
#include "ol_loader/verify.hpp"

namespace ol::loader {

namespace {

/* Such as "e8 40 2e 38 f9". */
std::string codeAt(const Process &process, uint64_t address) {
    const auto code = process.read<std::array<uint8_t, 16>>(address);
    if (!code) {
        return "nothing that can be read";
    }
    constexpr std::string_view digits = "0123456789abcdef";
    std::string text;
    for (const uint8_t byte : *code) {
        text += text.empty() ? "" : " ";
        text += digits[byte >> 4U];
        text += digits[byte & 0xfU];
    }
    return text;
}

/* Where a call or a jump goes. */
std::optional<uint64_t> targetAt(const Process &process, uint64_t address) {
    constexpr uint8_t call = 0xe8;
    constexpr uint8_t jump = 0xe9;
    auto code = process.read<CallCode>(address);
    if (!code || (code->front() != call && code->front() != jump)) {
        return std::nullopt;
    }
    code->front() = call;
    return targetOfCall(*code, address);
}

/* The folders in /data that the memory names, without what is in them. A few are enough. */
std::vector<std::string> foldersIn(const Process &process, const MemoryRange &memory) {
    constexpr std::string_view start = "/data/";
    constexpr size_t longest = 64;
    constexpr size_t part = 0x100000;
    constexpr uint64_t mostToRead = 0x4000000;
    constexpr size_t mostFolders = 4;
    const auto isOfName = [](uint8_t letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
               (letter >= '0' && letter <= '9') || letter == '_' || letter == '-' || letter == '.';
    };

    std::vector<std::string> folders;
    std::vector<uint8_t> bytes(part + longest); /* a name may go on in the next part */
    const uint64_t end = std::min(memory.end, memory.start + mostToRead);
    for (uint64_t at = memory.start; at < end && folders.size() < mostFolders; at += part) {
        const std::span<uint8_t> here = std::span(bytes).first(std::min<uint64_t>(bytes.size(), end - at));
        if (!process.readBytes(at, here)) {
            continue;
        }
        for (auto found = here.begin(); folders.size() < mostFolders; found++) {
            found = std::search(found, here.end(), start.begin(), start.end());
            if (found == here.end()) {
                break;
            }
            const auto name = found + start.size();
            const auto nameEnd = std::find_if_not(name, here.end(), isOfName);
            std::string folder(found, nameEnd);
            if (nameEnd != name && folder.size() <= longest && std::ranges::find(folders, folder) == folders.end()) {
                folders.push_back(std::move(folder));
            }
        }
    }
    return folders;
}

/* Logs who it may be, and returns whether it is this menu. */
bool isThisMenu(const Game &game, uint64_t target, std::string_view folder) {
    const std::vector<MemoryRange> all = game.process.memory();
    const auto memory =
        std::ranges::find_if(all, [target](const MemoryRange &one) { return target >= one.start && target < one.end; });
    log("frames: it goes to ", Hex{target}, ", with ", codeAt(game.process, target));
    if (memory == all.end()) {
        log("frames: the console does not say what memory that is");
        return false;
    }
    log("frames: that is in ", Hex{memory->start}, " to ", Hex{memory->end}, ", rights ", memory->protection);
    if (memory->start == game.base) {
        return false;
    }
    bool isOurs = false;
    for (const std::string &name : foldersIn(game.process, *memory)) {
        log("frames: it uses ", name);
        isOurs = isOurs || name == folder;
    }
    return isOurs;
}

void logSlots(const Game &game) {
    const auto in = [&game](AddressId slot) { return Hex{game.process.readPointer(game.address(slot))}; };
    log("frames: the slots hold: scripts ", in(addresses::scriptSlot), ", render ", in(addresses::acquireSlot),
        ", image ", in(addresses::imageSlot), ", sound ", in(addresses::soundSlot), ", controller ",
        in(addresses::padSlot));
}

} // namespace

CallsOf whoHasTheCalls(const Game &game, std::string_view folder) {
    struct Place {
        AddressId call;
        uint32_t native;
    };
    const uint64_t lock = game.address(addresses::lockAcquire);
    CallsOf owner = CallsOf::Game;
    for (const Place &place : {Place{.call = addresses::frameHook, .native = natives::playerHandle.index},
                               Place{.call = addresses::secondFrameHook, .native = natives::entityPosition.index}}) {
        const uint64_t address = game.address(place.call);
        const auto code = game.process.read<CallCode>(address);
        if (code && isCall(*code, address, lock)) {
            continue;
        }
        log("frames: ", Hex{address}, " is not the game's own call, it holds ", codeAt(game.process, address));
        log("frames: its function starts with ", codeAt(game.process, game.build->entry(place.native, game.base)));
        const std::optional<uint64_t> target = targetAt(game.process, address);
        if (target && isThisMenu(game, *target, folder)) {
            return CallsOf::ThisMenu;
        }
        owner = CallsOf::AnotherProgram;
    }
    if (owner != CallsOf::Game) {
        log("frames: the call should go to ", Hex{lock}, ", with ", codeAt(game.process, lock));
        logSlots(game);
    }
    return owner;
}

} // namespace ol::loader
