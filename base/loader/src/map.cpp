#include "ol_loader/inject.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <memory>
#include <utility>

#include "core/host.hpp"
#include "core/settings_tab_abi.hpp"
#include "core_image.hpp"
#include "ol_loader/code_hooks.hpp"
#include "ol_loader/file_desk.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/game_natives.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/relocations.hpp"
#include "ol_loader/settings_places.hpp"
#include "ol_loader/verify.hpp"
#include "ol_version.hpp"
#include "ui_images.hpp"

namespace ol::loader {

namespace {

static_assert(std::size(artwork::headers) <= Host::mostHeaders, "menu/assets/headers has too many pictures");

/* Gives out parts of the region one after the other. */
class RegionPlan {
  public:
    constexpr size_t reserve(size_t size) {
        constexpr size_t alignment = 16;
        const size_t start = (size_ + alignment - 1) / alignment * alignment;
        size_ = start + size;
        return start;
    }

    constexpr void startPage() { size_ = remote::wholePages(size_); }

    [[nodiscard]] constexpr size_t size() const { return size_; }

  private:
    size_t size_ = 0;
};

/*
 * Where each part goes in the region. All code comes first, on pages of its own:
 *
 *     trampolines, code of the core            in a game that hides its code, these can be run but not written
 *     constants and variables of the core      and the rest can be written but not run
 *     host table, settings, images, shared block
 *     room for mods, when there are any
 */
struct Layout {
    size_t trampolines;
    size_t codeHooks;
    size_t core;
    size_t host;
    size_t version;
    size_t title;
    size_t settings;
    size_t shared;
    size_t headers[std::size(artwork::headers)];
    size_t footer;
    size_t natives;
    size_t mods;
    size_t size;

    static constexpr size_t modsSize = 0x2000000;

    static Layout of(const Game &game, size_t settingsSize, std::optional<size_t> nativeCount) {
        RegionPlan plan;
        Layout at = {};
        at.trampolines = plan.reserve(LoadedCore::trampolinesSize);
        at.codeHooks = plan.reserve(CodeHooks::roomSize);
        plan.startPage();
        at.core = plan.reserve(image::memorySize);
        at.host = plan.reserve(sizeof(Host));
        at.version = plan.reserve(std::strlen(game.build->version) + 1);
        at.title = plan.reserve(game.title.size() + 1);
        at.settings = plan.reserve(settingsSize);
        at.shared = plan.reserve(sizeof(SharedBlock));
        for (size_t i = 0; i < std::size(at.headers); i++) {
            at.headers[i] = plan.reserve(artwork::headers[i].size());
        }
        at.footer = plan.reserve(sizeof artwork::footerData);
        if (nativeCount) {
            at.natives = plan.reserve(*nativeCount * sizeof(GameNative));
            plan.startPage();
            at.mods = plan.reserve(modsSize);
        }
        plan.startPage();
        at.size = plan.size();
        return at;
    }
};

/* Puts bytes at a place in the region. */
void put(const SharedMemory &memory, size_t place, Bytes bytes) {
    std::ranges::copy(bytes, memory.bytes().subspan(place).begin());
}

/* The core is linked at 0, and gets the addresses for its place in the game here. */
void putCore(const SharedMemory &memory, uint64_t region, const Layout &at) {
    const std::span<uint8_t> core = memory.bytes().subspan(at.core, std::size(image::bytes));
    std::ranges::copy(image::bytes, core.begin());
    std::vector<uint64_t> places((image::relocationsEnd - image::relocationsStart) / sizeof(uint64_t));
    std::memcpy(places.data(), image::bytes + image::relocationsStart, places.size() * sizeof(uint64_t));
    moveAddresses(core, places, region + at.core);
}

/* With the zero at its end. */
Bytes bytesOfText(const char *text) {
    return {reinterpret_cast<const uint8_t *>(text), std::strlen(text) + 1};
}

/* The functions of the game that its scripts may call, as far as they were looked for. */
struct GameNatives {
    std::vector<GameNative> all;
    bool isCertain = false; /* so that the menu may use those it did not know */
    bool hasMods = false;   /* they need room, and the list */
};

/* What the menu knows is certain, and tells whether the others are right. */
GameNatives listNatives(const Game &game) {
    std::vector<GameNative> natives = findNatives(game.process, game.base, game.address(addresses::codeEnd));
    int32_t same = 0;
    int32_t different = 0;
    for (uint32_t i = 0; i < offsetCount; i++) {
        const uint64_t handler = game.build->entry(i, game.base);
        if (offsetEntries[static_cast<int32_t>(i)].kind != OffsetKind::Native || handler == unknownOffset) {
            continue;
        }
        const uint64_t id = offsetEntries[static_cast<int32_t>(i)].uid;
        const auto found = std::ranges::lower_bound(natives, id, {}, &GameNative::id);
        if (found == natives.end() || found->id != id) {
            natives.insert(found, {.id = id, .handler = handler});
        } else if (found->handler == handler) {
            same++;
        } else {
            different++;
            found->handler = handler;
        }
    }
    log("map: ", natives.size(), " functions of the game, ", same, " as expected, ", different, " not");
    constexpr int32_t mostWrong = 20; /* of all, one in so many */
    const bool isCertain = different * mostWrong < same;
    return {.all = std::move(natives), .isCertain = isCertain};
}

/* Those that the menu knows only by their id. */
void addLateNatives(const std::vector<GameNative> &natives, Host &host) {
    int32_t found = 0;
    int32_t missing = 0;
    for (uint32_t i = 0; i < offsetCount; i++) {
        const OffsetEntry &entry = offsetEntries[static_cast<int32_t>(i)];
        if (entry.kind != OffsetKind::Native || entry.uid == 0 || host.offsets[i] != unknownOffset) {
            continue;
        }
        if (const uint64_t handler = handlerOf(natives, entry.uid)) {
            host.offsets[i] = handler;
            found++;
        } else {
            log("map: ", entry.name, " was not found");
            missing++;
        }
    }
    log("map: found ", found, " more functions, ", missing, " not");
}

/* Puts the host table there, and what it points to. */
void putHost(const Game &game, const std::string &settings, const GameNatives &natives, const SharedMemory &memory,
             uint64_t region, const Layout &at) {
    const Process &process = game.process;
    const uint64_t clock = process.systemFunction("sceKernelGetProcessTime");
    if (clock == 0) {
        log("map: sceKernelGetProcessTime not found, the menu has no clock");
    }

    const uint64_t rights = process.systemFunction("sceKernelQueryMemoryProtection");
    if (rights == 0) {
        log("map: sceKernelQueryMemoryProtection not found, the menu can't check memory");
    }

    const auto host = std::make_unique<Host>();
    for (uint32_t i = 0; i < offsetCount; i++) {
        host->offsets[i] = game.build->entry(i, game.base);
    }
    if (natives.isCertain) {
        addLateNatives(natives.all, *host);
    }
    /* These are addresses in the game, not here. */
    host->imageBase = game.base;
    host->clock = reinterpret_cast<uint64_t (*)()>(clock);
    host->memoryRights = reinterpret_cast<int32_t (*)(const void *, void **, void **, uint32_t *)>(rights);
    host->headerCount = static_cast<int32_t>(std::size(at.headers));
    for (size_t i = 0; i < std::size(at.headers); i++) {
        host->headers[i] = artwork::headers[i];
        host->headers[i].data = reinterpret_cast<const uint8_t *>(region + at.headers[i]);
    }
    host->footer = artwork::footer;
    host->footer.data = reinterpret_cast<const uint8_t *>(region + at.footer);
    host->gameVersion = reinterpret_cast<const char *>(region + at.version);
    host->gameTitle = reinterpret_cast<const char *>(region + at.title);
    host->shared = reinterpret_cast<SharedBlock *>(region + at.shared);
    if (!process.hidesCode()) {
        host->settingsPlaces = findSettingsPlaces(
            process, {.start = game.base,
                      .end = game.address(addresses::codeEnd),
                      .textFiles = game.address(addresses::textFiles),
                      .pageAttribute = game.address(addresses::settingAttributes) + settingsAbi::pagePlace});
    }
    host->mods.isPossible = !process.hidesCode();
    if (natives.hasMods) {
        host->mods.bytes = reinterpret_cast<uint8_t *>(region + at.mods);
        host->mods.size = Layout::modsSize;
        host->mods.natives = reinterpret_cast<const GameNative *>(region + at.natives);
        host->mods.nativeCount = static_cast<int32_t>(natives.all.size());
        put(memory, at.natives,
            {reinterpret_cast<const uint8_t *>(natives.all.data()), natives.all.size() * sizeof(GameNative)});
    }
    if (!settings.empty()) {
        host->settings = reinterpret_cast<const char *>(region + at.settings);
        host->settingsLength = settings.size();
    }
    const auto shared = std::make_unique<SharedBlock>();
    shared->magic = SharedBlock::expectedMagic;

    log("map: core at ", Hex{region + at.core}, ", settings ", settings.size(), " bytes");
    put(memory, at.version, bytesOfText(game.build->version));
    put(memory, at.title, bytesOfText(game.title.c_str()));
    put(memory, at.shared, bytesOf(*shared));
    put(memory, at.settings, {reinterpret_cast<const uint8_t *>(settings.data()), settings.size()});
    for (size_t i = 0; i < std::size(at.headers); i++) {
        put(memory, at.headers[i], {artwork::headers[i].data, artwork::headers[i].size()});
    }
    put(memory, at.footer, artwork::footerData);
    put(memory, at.host, bytesOf(*host));
}

/* Into the game. Returns where it is there. */
std::optional<uint64_t> share(const Game &game, const SharedMemory &memory, FramesFrom frames) {
    const std::optional<uint64_t> place =
        game.process.hidesCode() ? remote::map(game.process.id(), memory) : mapNearCode(game, memory, frames);
    SharedMemory::removeName();
    return place;
}

std::optional<LoadedCore> load(Game &game, const GameNatives &natives, FramesFrom frames) {
    Process &process = game.process;
    std::string settings = readFile(files::settings).value_or("");
    settings.resize(std::min(settings.size(), size_t{SharedBlock::settingsCapacity}));
    const Layout at =
        Layout::of(game, settings.size(), natives.hasMods ? std::optional(natives.all.size()) : std::nullopt);

    std::optional<SharedMemory> memory = SharedMemory::create(at.size);
    if (!memory) {
        return std::nullopt;
    }
    const std::optional<uint64_t> place = share(game, *memory, frames);
    if (!place) {
        log("map: could not share ", Hex{at.size}, " bytes with pid ", process.id());
        return std::nullopt;
    }
    const uint64_t region = *place;
    if (!process.hidesCode() && !process.makeExecutable(region, at.size)) {
        log("map: could not make ", Hex{region}, " executable");
        return std::nullopt;
    }
    putCore(*memory, region, at);
    putHost(game, settings, natives, *memory, region, at);
    /* The core starts by itself on the first hooked call once it sees the host table. */
    put(*memory, at.core + image::bootHost, bytesOf(uint64_t{region + at.host}));
    process.share(std::move(*memory), region);
    log("map: ", Hex{at.size}, " bytes at ", Hex{region});

    const uint64_t core = region + at.core;
    return LoadedCore{
        .trampolines = region + at.trampolines,
        .codeHooks = region + at.codeHooks,
        .shared = region + at.shared,
        .tick = core + image::tick,
        .pad = core + image::pad,
        .render = core + image::render,
        .image = core + image::image,
        .sound = core + image::sound,
        .codeSize = remote::wholePages(at.core + image::codeEnd),
    };
}

} // namespace

std::optional<LoadedCore> loadCore(Game &game, FramesFrom frames) {
    GameNatives natives;
    if (!game.process.hidesCode()) {
        natives = listNatives(game);
        natives.hasMods = hasMods(files::mods);
    }
    if (natives.hasMods) {
        if (std::optional<LoadedCore> core = load(game, natives, frames)) {
            return core;
        }
        log("map: no room for mods, the menu starts without them");
        natives.hasMods = false;
    }
    return load(game, natives, frames);
}

} // namespace ol::loader
