#include <algorithm>
#include <cstddef>
#include <string>

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "ol_build.hpp"
#include "ol_loader/code_hooks.hpp"
#include "ol_loader/crash_report.hpp"
#include "ol_loader/file_desk.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/frame_calls.hpp"
#include "ol_loader/game_data_folder.hpp"
#include "ol_loader/inject.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/model_folder.hpp"
#include "ol_loader/music_player.hpp"
#include "ol_loader/online.hpp"
#include "ol_loader/remote.hpp"
#include "ol_loader/script_folder.hpp"
#include "ol_loader/update.hpp"
#include "ol_loader/verify.hpp"
#include "ol_loader/wait.hpp"
#include "ol_version.hpp"

extern "C" {
int32_t sceKernelGetCpuTemperature(int32_t *degrees);
int32_t sceKernelGetSocSensorTemperature(int32_t sensor, int32_t *degrees);
}

using namespace ol;
using namespace ol::loader;

namespace {

/* In percent. Only one of the system's libraries has the function, and it may not be there. */
std::optional<int32_t> readFanSpeed() {
    using GetDuty = int32_t(uint16_t * duty, void *details);
    constexpr int32_t fullDuty = 1024;
    static auto *const getDuty = [] {
        void *const library = dlopen("libkernel_sys.sprx", RTLD_LAZY);
        return reinterpret_cast<GetDuty *>(library ? dlsym(library, "sceKernelGetCurrentFanDuty") : nullptr);
    }();
    uint16_t duty = 0;
    std::array<uint64_t, 16> details = {}; /* not known what it writes there */
    if (!getDuty || getDuty(&duty, details.data()) != 0 || duty > fullDuty) {
        return std::nullopt;
    }
    return (duty * 100 + (fullDuty / 2)) / fullDuty;
}

/* Does the file work for the core, which leaves its log and settings in the shared block. */
class CoreMailbox {
  public:
    CoreMailbox(const Process &process, uint64_t shared) : process_(process), shared_(shared) {}

    void poll() {
        copyLog();
        copySettings();
        if (polls_++ % pollsBetweenReadings == 0) {
            tellReadings();
        }
    }

  private:
    static constexpr uint32_t pollsBetweenReadings = 40;

    /* The next time will do when a write fails. */
    void tellReadings() const {
        constexpr int32_t firstSensor = 0;
        int32_t cpu = 0;
        int32_t chip = 0;
        if (sceKernelGetCpuTemperature(&cpu) == 0) {
            static_cast<void>(process_.write(shared_ + offsetof(SharedBlock, cpuTemperature), bytesOf(cpu)));
        }
        if (sceKernelGetSocSensorTemperature(firstSensor, &chip) == 0) {
            static_cast<void>(process_.write(shared_ + offsetof(SharedBlock, chipTemperature), bytesOf(chip)));
        }
        if (const auto fan = readFanSpeed()) {
            static_cast<void>(process_.write(shared_ + offsetof(SharedBlock, fanSpeed), bytesOf(*fan)));
        }
    }

    [[nodiscard]] std::optional<uint32_t> readNumber(size_t place) const {
        return process_.read<uint32_t>(shared_ + place);
    }

    void copyLog() {
        using Line = std::array<char, SharedBlock::logLineSize>;
        constexpr uint32_t lineCount = SharedBlock::logLineCount;
        const uint32_t tail = readNumber(offsetof(SharedBlock, logTail)).value_or(0);
        if (tail <= logSeen_) {
            return;
        }
        for (uint32_t i = std::max(logSeen_, tail > lineCount ? tail - lineCount : 0); i < tail; i++) {
            const uint64_t place = offsetof(SharedBlock, logLines) + ((i % lineCount) * sizeof(Line));
            auto line = process_.read<Line>(shared_ + place);
            if (!line) {
                break;
            }
            line->back() = '\0';
            log("core: ", line->data());
        }
        logSeen_ = tail;
    }

    void copySettings() {
        const uint32_t sequence = readNumber(offsetof(SharedBlock, settingsSequence)).value_or(settingsSeen_);
        const uint32_t length = readNumber(offsetof(SharedBlock, settingsLength)).value_or(0);
        if (sequence == settingsSeen_ || length > SharedBlock::settingsCapacity) {
            return;
        }
        std::string text(length, '\0');
        const std::span bytes(reinterpret_cast<uint8_t *>(text.data()), text.size());
        if (!process_.readBytes(shared_ + offsetof(SharedBlock, settings), bytes)) {
            return;
        }
        const SettingsCopy copy = {
            .sequence = sequence,
            .text = text,
            .sequenceAfter = readNumber(offsetof(SharedBlock, settingsSequence)).value_or(0),
            .magic = readNumber(offsetof(SharedBlock, magic)).value_or(0),
        };
        if (!copy.isWhole()) {
            return;
        }
        if (replaceFile(files::settings, text)) {
            log("settings saved (", length, " bytes)");
        } else {
            log("settings: could not write ", files::settings);
        }
        settingsSeen_ = sequence;
    }

    Process process_;
    uint64_t shared_;
    uint32_t logSeen_ = 0;
    uint32_t settingsSeen_ = 0;
    uint32_t polls_ = 0;
};

int lockFile = -1;

/* A waiting loader is easy to send twice, and two of them would both patch the game. The lock goes
 * away with the process that holds it. */
bool isOnlyLoader() {
    mkdir(files::folder, 0777);
    lockFile = open(files::lock, O_CREAT | O_RDWR, 0666);
    return lockFile < 0 || flock(lockFile, LOCK_EX | LOCK_NB) == 0;
}

/* For a newer version of this loader. */
void endLock() {
    if (lockFile >= 0) {
        close(lockFile);
        lockFile = -1;
    }
}

/* Tells the user and the menu what the updater finds out. */
class UpdateNews {
  public:
    UpdateNews(const UpdatePlaces &places, bool isWanted) : updater_(places), isWanted_(isWanted) {
        if (isWanted) {
            updater_.start();
        }
    }

    /* `shared` is 0 until the menu is in the game. */
    void poll(const Process *process, uint64_t shared) {
        const UpdateState state = isWanted_ ? updater_.state() : UpdateState::Off;
        if (state != known_) {
            known_ = state;
            isTold_ = false;
            tell(state);
        }
        if (!isTold_ && process && shared != 0) {
            UpdateBox box = {};
            copyText(box.version, updater_.version().c_str());
            const bool hasVersion =
                state == UpdateState::Loading || state == UpdateState::Ready || state == UpdateState::Broken;
            const uint64_t place = shared + offsetof(SharedBlock, update);
            isTold_ = (!hasVersion || process->write(place + offsetof(UpdateBox, version), bytesOf(box.version))) &&
                      process->write(place + offsetof(UpdateBox, state), bytesOf(static_cast<uint32_t>(state)));
        }
    }

    /* When this version does not work here, a newer one is all the more wanted. */
    void finish() {
        constexpr int mostSeconds = 120;
        for (int i = 0; i < mostSeconds; i++) {
            poll(nullptr, 0);
            if (known_ != UpdateState::Checking && known_ != UpdateState::Loading) {
                return;
            }
            sleep(1);
        }
    }

  private:
    void tell(UpdateState state) const {
        const char *const version = updater_.version().c_str();
        switch (state) {
        case UpdateState::Newest:
            log("update: this is the newest version");
            break;
        case UpdateState::Loading:
            log("update: loading ", version);
            break;
        case UpdateState::Ready:
            log("update: ", version, " is ready for the next start");
            notify("Version ", version, " is downloaded. It starts the next time you load the menu.");
            break;
        case UpdateState::NoAnswer:
            log("update: nothing found, or no internet");
            break;
        default:
            break;
        }
    }

    Updater updater_;
    bool isWanted_;
    bool isTold_ = false;
    UpdateState known_ = UpdateState::Checking;
};

/* It may still be starting when the loader is sent. */
bool waitForRemoteCalls(const Process &process) {
    constexpr int mostSeconds = 20;
    for (int i = 0; i < mostSeconds; i++) {
        if (remote::isAvailable(process.id())) {
            return true;
        }
        if (i == 0) {
            log("wait: the game hides its code, and kstuff does not answer yet");
        }
        sleep(1);
    }
    return false;
}

/* Two menus of ours that load at the same moment would change the same places halfway through each other. So one waits
 * for the other. The lock goes away with the process that holds it. */
class MyTurn {
  public:
    MyTurn() : file_(open("/data/.xyral_loading", O_CREAT | O_RDWR, 0666)) {
        if (file_ >= 0) {
            static_cast<void>(flock(file_, LOCK_EX));
        }
    }
    MyTurn(const MyTurn &) = delete;
    MyTurn &operator=(const MyTurn &) = delete;
    ~MyTurn() {
        if (file_ >= 0) {
            close(file_);
        }
    }

  private:
    int file_;
};

/* Where the frames come from, or nothing when this menu is in the game already. A menu takes two calls for them. When
 * another program has those, or this copy of the game has other code there, the scripts do as well. */
std::optional<FramesFrom> chooseFrames(const Game &game) {
#ifdef OL_BESIDE_A_MENU
    static_cast<void>(game);
    return FramesFrom::Scripts;
#else
    if (game.process.hidesCode()) { /* then there is only one way */
        return FramesFrom::Scripts;
    }
    switch (whoHasTheCalls(game, files::folder)) {
    case CallsOf::Game:
        break;
    case CallsOf::AnotherProgram:
        log("frames: the scripts give them instead");
        return FramesFrom::Scripts;
    case CallsOf::ThisMenu:
        return std::nullopt;
    }
    return FramesFrom::Calls;
#endif
}

std::optional<LoadedCore> inject(Game &game) {
    const MyTurn turn;
    const std::optional<FramesFrom> frames = chooseFrames(game);
    if (!frames) {
        log("frames: this menu is in the game already; nothing was written");
        notify("Already in the game. Restart the game to load it again.");
        return std::nullopt;
    }
    std::optional<LoadedCore> core = loadCore(game, *frames);
    if (core && !(game.process.hidesCode() ? installDataHooks(game, *core) : installHooks(game, *core, *frames))) {
        core.reset();
    }
    if (!core) {
        notify("The menu could not be loaded. See loader.log.");
    }
    return core;
}

} // namespace

int main() {
    const bool isOnly = isOnlyLoader();
    const UpdatePlaces places = {
        .name = version::menuId, .version = version::menu, .folder = std::string(files::folder) + "/update"};
    const bool isUpdated = wantsUpdates(readFile(files::settings).value_or(""));
    const NewerOne newer = isOnly && isUpdated ? startNewer(places, giveInviteTo, endLock) : NewerOne::None;
    if (newer == NewerOne::Started) {
        return 0;
    }
    /* Otherwise the log is still in use by the other loader. */
    if (isOnly) {
        startNewLog();
    }
    log(version::menuName, " ", version::menu, " (base ", version::base, "), Build ID ", version::build, ", firmware ",
        Hex{kernel_get_fw_version()});
    if (!isOnly) {
        log("another loader is already running; exiting");
        notify("Already running.");
        return 0;
    }

    if (newer == NewerOne::Broken) {
        log("update: the newer version did not start three times, so this one is used");
        notify("The newer version did not start. You have this one until the next update.");
    } else if (newer == NewerOne::Refused) {
        log("update: the newer version could not be started, as no ELF loader answers on port ", places.loaderPort);
    }
    const Trial trial(places);
    UpdateNews news(places, isUpdated);

    std::optional<Game> game = waitForGame();
    if (!game) {
        return 0;
    }
    if (game->process.hidesCode() && !waitForRemoteCalls(game->process)) {
        log("wait: no answer from kstuff; nothing was written");
        notify("This copy of the game needs kstuff. Load it, then send the menu again.");
        return 1;
    }
    if (!waitForStoryMode(*game)) {
        log("wait: never reached story mode; nothing was written");
        notify("Story mode did not start. Send the menu again.");
        return 0;
    }

    trial.goesIntoTheGame();
    const std::optional<LoadedCore> core = inject(*game);
    if (!core) {
        news.finish();
        return 1;
    }

    CoreMailbox mailbox(game->process, core->shared);
    const CodeHooks codeHooks(game->process, core->shared + offsetof(SharedBlock, codeHooks), core->codeHooks);
    MusicPlayer music(game->process, core->shared + offsetof(SharedBlock, music), files::music);
    ScriptFolder scripts(game->process, core->shared + offsetof(SharedBlock, scripts), files::scripts);
    FileDesk desk(game->process, core->shared + offsetof(SharedBlock, files), {files::xml, files::mods, files::looks});
    GameDataFolder dataFolder(systemMounts(), game->title, files::shownFolder);
    ModelFolder models(
        *game, core->shared + offsetof(SharedBlock, models),
        {.cars = files::cars, .clothes = files::clothes, .exported = files::exported, .memory = files::customModels},
        dataFolder);
    Online online(game->process, core->shared + offsetof(SharedBlock, online), version::menuName, XL_PORT,
                  inviteInFile());
    constexpr uint32_t stepsBetweenPolls = 5;
    constexpr uint32_t stepMicroseconds = 10'000;
    constexpr int quickTurns = 4;                 /* in a step, so that what others do is here sooner */
    constexpr uint32_t stepsUntilItWorks = 3'000; /* half a minute */
    for (uint32_t step = 0; !game->process.isGone(); step++) {
        const bool isPollDue = step % stepsBetweenPolls == 0;
        if (step == stepsUntilItWorks) {
            trial.works();
        }
        if (isPollDue) {
            mailbox.poll();
            codeHooks.poll();
            scripts.poll();
            desk.poll();
            models.poll();
            news.poll(&game->process, core->shared);
        }
        if (isPollDue || music.isPlaying()) {
            music.poll();
        }
        const int turns = online.isPlaying() ? quickTurns : 1;
        for (int turn = 0; turn < turns; turn++) {
            online.poll();
            usleep(stepMicroseconds / static_cast<uint32_t>(turns));
        }
    }
    mailbox.poll(); /* the last lines of the core say what it did when the game crashed */
    log("game exited");
    logCrash(game->process.id());
    return 0;
}
