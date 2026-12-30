#include "misc/graphics.hpp"

#include "misc/misc.hpp"
#include "settings/game_tab.hpp"

using namespace ol;

namespace {

bool sixtyFrames;
int32_t pictureSize;
int32_t shadows;
int32_t reflections;
int32_t fog;
int32_t drawDistance;

/* --- The frame rate -------------------------------------------------------------------------- */

/* Microseconds. The game itself only lets the screen show each picture twice. */
constexpr uint32_t sixtyTime = 16667;
constexpr uint32_t thirtyTime = 33333;

/* The game counts each picture as at least this long, so at a higher rate everything would run faster. Seconds. */
constexpr float shortestTime = 1.0F / 3000.0F;

constexpr uint32_t sixtyRate = 60;

/* The game works the time out from a rate at two places: for its settings, and for what sets a rate of its own. There
 * it compares the rate, in eax, with 1000. */
uint32_t rateUses;

CodeHook::Next raiseRate(Registers &registers) {
    if (__atomic_load_n(&sixtyFrames, __ATOMIC_RELAXED)) {
        registers.rax = sixtyRate;
        __atomic_fetch_add(&rateUses, 1, __ATOMIC_RELAXED);
    }
    return CodeHook::Next::GoOn;
}

constexpr CodeHook rateHooks[] = {
    CodeHook(menu::addresses::frameRateChosen, {0x3d, 0xe8, 0x03, 0x00, 0x00}, raiseRate),
    CodeHook(menu::addresses::frameRateForced, {0x3d, 0xe8, 0x03, 0x00, 0x00}, raiseRate),
};

struct FrameLimit {
    bool isRaised = false;
    bool isStrange = false; /* the game has something else there */
    float shortest = 0.0F;  /* what the game had */
    float aimed = 0.0F;

    static void setTime(uint32_t time) {
        constexpr uint8_t workOutAgain = 0xff;
        memory::write<uint32_t>(menu::addresses::frameTime.get(), time);
        memory::write<uint8_t>(menu::addresses::frameLock.get(), workOutAgain);
    }

    void raise() {
        const uintptr_t shortestPlace = menu::addresses::frameShortest.get();
        const uintptr_t aimedPlace = menu::addresses::frameAimed.get();
        if (!isRaised) {
            const auto now = memory::read<float>(shortestPlace);
            const auto aim = memory::read<float>(aimedPlace);
            const auto isTime = [](float time) { return time >= 0.0F && time < 1.0F; };
            if (!isTime(now) || !isTime(aim)) {
                if (!isStrange) {
                    log("graphics: the game's shortest times are not what was expected");
                }
                isStrange = true;
                return;
            }
            shortest = now;
            aimed = aim;
            isRaised = true;
            char line[96];
            log(TextWriter(line)
                    .append("graphics: 60 FPS on, the game had ",
                            memory::read<uint32_t>(menu::addresses::frameTime.get()))
                    .text());
        }
        for (const CodeHook &hook : rateHooks) {
            hook.install();
        }
        /* A loading screen or a scene may set them again. */
        if (memory::read<float>(shortestPlace) != shortestTime || memory::read<float>(aimedPlace) != shortestTime) {
            memory::write<float>(shortestPlace, shortestTime);
            memory::write<float>(aimedPlace, shortestTime);
        }
        if (memory::read<uint32_t>(menu::addresses::frameTime.get()) != sixtyTime) {
            setTime(sixtyTime);
        }
    }

    void lower() {
        if (!isRaised) {
            return;
        }
        isRaised = false;
        setTime(thirtyTime);
        memory::write<float>(menu::addresses::frameShortest.get(), shortest);
        memory::write<float>(menu::addresses::frameAimed.get(), aimed);
        log("graphics: 60 FPS off");
    }
};

FrameLimit frameLimit;

constexpr auto frameNeeds = needs<menu::addresses::frameTime, menu::addresses::frameLock,
                                  menu::addresses::frameShortest, menu::addresses::frameAimed>;

/* --- The size of the picture ----------------------------------------------------------------- */

/* Of the size that goes to the screen. The game draws two thirds of it, and makes the rest up. Each of these gives
 * a width and a height that can be divided by 4, as some of its effects need. */
constexpr float normalScale = 2.0F / 3.0F;
constexpr float sizeScales[] = {normalScale, 0.6F, 0.5F, 0.45F};
constexpr const char *sizeNames[] = {"Normal", "90%", "75%", "68%", nullptr};
static_assert(count(sizeNames) == count(sizeScales) + 1);

/* vmovlps [rdi + 0x90], xmm0: the game puts the two scales there and returns */
uint32_t scaleUses;

CodeHook::Next putScale(Registers &registers) {
    constexpr uintptr_t scalePlace = 0x90;
    const int32_t size = __atomic_load_n(&pictureSize, __ATOMIC_RELAXED);
    if (size <= 0 || size >= count(sizeScales)) {
        return CodeHook::Next::GoOn;
    }
    float *const scales = reinterpret_cast<float *>(registers.rdi + scalePlace);
    scales[0] = sizeScales[size];
    scales[1] = sizeScales[size];
    __atomic_fetch_add(&scaleUses, 1, __ATOMIC_RELAXED);
    return CodeHook::Next::Return;
}

constexpr CodeHook scaleHook(menu::addresses::pictureScale, {0xc5, 0xf8, 0x13, 0x87, 0x90, 0x00, 0x00, 0x00}, putScale);

/* --- The game's own graphics settings -------------------------------------------------------- */

/*
 * The game keeps two copies: the settings in use, and those that it takes over when it is asked to. It then takes all
 * of them, so the two must be the same except for what changes here. The frame rate is one of them.
 */
class GameGraphics {
  public:
    enum class State : uint8_t { Unknown, Missing, Strange, Loading, Waiting, Asked, InUse, NotTaken };

    void reset() { *this = {}; }

    /* A few times a second are enough. */
    void update() {
        constexpr int32_t framesBetween = 15;
        if (!isTick(framesBetween)) {
            return;
        }
        manager_ = memory::readPointer(memory::readPointer(menu::addresses::gameSettings.get()) + 8);
        const State before = state_;
        state_ = look(manager_);
        if (state_ != before && (state_ == State::Strange || state_ == State::Loading)) {
            tellNumbers();
        }
    }

    /* What the user chose now. */
    void changed() { tries_ = 0; }

    void write(TextWriter &out) const {
        switch (state_) {
        case State::Unknown:
            out.append("not looked at yet");
            break;
        case State::Missing:
            out.append("not found");
            break;
        case State::Strange:
            writeNumbers(out.append("other: "));
            break;
        case State::Loading:
            writeNumbers(out.append("loading: "));
            break;
        case State::Waiting:
            out.append("changing them");
            break;
        case State::Asked:
            out.append("asked the game, try ", tries_);
            break;
        case State::InUse:
            out.append("in use");
            break;
        case State::NotTaken:
            out.append("the game did not take them");
            break;
        }
    }

  private:
    enum class Kind : uint8_t { Number, Byte };

    struct Field {
        uint32_t place; /* in the copy in use, from the manager */
        Kind kind;
        const int32_t &choice;
        int32_t from;  /* the first choice that lowers it */
        uint32_t less; /* the value for that */
    };

    static constexpr int32_t fieldCount = 8;
    static const Field fields[fieldCount];

    static constexpr uintptr_t inUse = 0x808;
    static constexpr uintptr_t wanted = 0xea8;
    static constexpr size_t copySize = wanted - inUse;
    static constexpr uint32_t ratePlace = 0xe1c;

    static uint32_t readField(uintptr_t place, Kind kind) {
        return kind == Kind::Byte ? memory::read<uint8_t>(place) : memory::read<uint32_t>(place);
    }

    State look(uintptr_t manager) {
        if (manager == 0) {
            return State::Missing;
        }
        if (!isExpected(manager)) {
            return State::Strange;
        }
        if (memory::read<uint8_t>(manager + askPlace) != 0 || memory::read<uint8_t>(manager + busyPlace) != 0) {
            quietLooks_ = 0;
            return state_;
        }
        /* That they are loaded is only known for one version of the game, so do not wait for it forever. */
        constexpr int32_t looksToLoad = 40;
        if (!isLoaded(manager) && loadingLooks_ < looksToLoad) {
            loadingLooks_++;
            return State::Loading;
        }
        if (!hasNormal_) {
            learn(manager);
        }
        if (!differs(manager)) {
            quietLooks_ = 0;
            tries_ = 0;
            return State::InUse;
        }
        constexpr int32_t looksToWait = 3;
        constexpr int32_t mostTries = 4;
        if (tries_ >= mostTries) {
            return State::NotTaken;
        }
        if (++quietLooks_ < looksToWait) {
            return tries_ == 0 ? State::Waiting : State::Asked;
        }
        quietLooks_ = 0;
        if (!isUpToDate_ && !isSame(manager)) {
            /* The second copy is an old one, which the game only brings up to date when it uses it. */
            log("graphics: the game's second copy was an old one");
            bringUpToDate(manager);
            isUpToDate_ = true;
            return State::Waiting;
        }
        isUpToDate_ = false;
        tries_++;
        ask(manager);
        return State::Asked;
    }

    static bool isLoaded(uintptr_t manager) {
        constexpr uint32_t loaded = 2;
        constexpr uint32_t loadedFlag = 8;
        return memory::read<uint32_t>(manager + statePlace) == loaded &&
               (memory::read<uint32_t>(manager + flagsPlace) & loadedFlag) != 0;
    }

    /* Whether both copies are where this looks for them. */
    static bool isExpected(uintptr_t manager) {
        return memory::read<uint8_t>(manager + askPlace) <= 1 && memory::read<uint8_t>(manager + busyPlace) <= 1 &&
               isCopy(manager + inUse) && isCopy(manager + wanted);
    }

    static bool isCopy(uintptr_t copy) {
        constexpr uintptr_t widthPlace = 0xe10 - inUse;
        constexpr uintptr_t heightPlace = 0xe14 - inUse;
        constexpr uint32_t mostQuality = 4;
        constexpr uint32_t lowestRate = 20;
        constexpr uint32_t highestRate = 120;
        const auto width = memory::read<uint32_t>(copy + widthPlace);
        const auto height = memory::read<uint32_t>(copy + heightPlace);
        const bool isPicture =
            (width == 3840 && height == 2160) || (width == 2560 && height == 1440) || (width == 1920 && height == 1080);
        for (const Field &field : fields) {
            const uint32_t value = readField(copy + field.place - inUse, field.kind);
            const bool isRate = field.place == ratePlace;
            if (isRate ? value < lowestRate || value > highestRate : value > mostQuality) {
                return false;
            }
        }
        return isPicture;
    }

    /* What tells a player with another version from one whose game is still loading. */
    void writeNumbers(TextWriter &out) const {
        out.append(memory::read<uint32_t>(manager_ + statePlace), " ", memory::read<uint32_t>(manager_ + flagsPlace));
        out.append(" ", memory::read<uint32_t>(manager_ + 0xe10), " ", memory::read<uint32_t>(manager_ + 0xe14));
        out.append(" ", memory::read<uint32_t>(manager_ + ratePlace));
    }

    void tellNumbers() const {
        char line[160];
        TextWriter text(line);
        write(text.append("graphics: the game's settings are "));
        log(text.text());
    }

    void learn(uintptr_t manager) {
        char line[160];
        TextWriter text(line);
        text.append("graphics: the game has");
        for (int32_t i = 0; i < fieldCount; i++) {
            normal_[i] = readField(manager + fields[i].place, fields[i].kind);
            text.append(' ').append(normal_[i]);
        }
        hasNormal_ = true;
        log(text.text());
    }

    [[nodiscard]] uint32_t valueFor(int32_t i) const {
        const Field &field = fields[i];
        if (field.place == ratePlace) {
            return sixtyFrames && normal_[i] < sixtyRate ? sixtyRate : normal_[i];
        }
        return field.choice >= field.from && field.less < normal_[i] ? field.less : normal_[i];
    }

    [[nodiscard]] bool differs(uintptr_t manager) const {
        for (int32_t i = 0; i < fieldCount; i++) {
            if (readField(manager + fields[i].place, fields[i].kind) != valueFor(i)) {
                return true;
            }
        }
        return false;
    }

    /* These parts are never the same: the head of the copy, and a text. */
    struct Part {
        uintptr_t start;
        uintptr_t end;
    };
    static constexpr Part parts[] = {
        {.start = 0x0, .end = 0x1c}, {.start = 0x20, .end = 0x620}, {.start = 0x630, .end = copySize}};

    /* Something of its own that each copy points to, which stays with it. */
    static bool isOwn(uintptr_t manager, uintptr_t at) {
        constexpr uintptr_t pointerSize = sizeof(uintptr_t);
        const auto isPointer = [](uint64_t value) {
            return value >> 32U != 0 && value >> 47U == 0 && value % pointerSize == 0;
        };
        const uintptr_t place = at / pointerSize * pointerSize;
        return isPointer(memory::read<uint64_t>(manager + inUse + place)) &&
               isPointer(memory::read<uint64_t>(manager + wanted + place));
    }

    static bool isDifferent(uintptr_t manager, uintptr_t at) {
        return memory::read<uint32_t>(manager + inUse + at) != memory::read<uint32_t>(manager + wanted + at) &&
               !isOwn(manager, at);
    }

    static bool isSame(uintptr_t manager) {
        for (const Part &part : parts) {
            for (uintptr_t at = part.start; at < part.end; at += sizeof(uint32_t)) {
                if (isDifferent(manager, at)) {
                    return false;
                }
            }
        }
        return true;
    }

    static void bringUpToDate(uintptr_t manager) {
        for (const Part &part : parts) {
            for (uintptr_t at = part.start; at < part.end; at += sizeof(uint32_t)) {
                if (isDifferent(manager, at)) {
                    memory::write<uint32_t>(manager + wanted + at, memory::read<uint32_t>(manager + inUse + at));
                }
            }
        }
    }

    void ask(uintptr_t manager) const {
        char line[160];
        TextWriter text(line);
        text.append("graphics: asked for");
        for (int32_t i = 0; i < fieldCount; i++) {
            const uintptr_t place = manager + fields[i].place - inUse + wanted;
            const uint32_t value = valueFor(i);
            if (fields[i].kind == Kind::Byte) {
                memory::write<uint8_t>(place, static_cast<uint8_t>(value));
            } else {
                memory::write<uint32_t>(place, value);
            }
            text.append(' ').append(value);
        }
        memory::write<uint8_t>(manager + askPlace, 1);
        log(text.text());
    }

    static constexpr uintptr_t statePlace = 0x800;
    static constexpr uintptr_t flagsPlace = 0x804;
    static constexpr uintptr_t askPlace = 0x22f0;
    static constexpr uintptr_t busyPlace = 0x22f3;

    uintptr_t manager_ = 0;
    State state_ = State::Unknown;
    uint32_t normal_[fieldCount] = {};
    bool hasNormal_ = false;
    bool isUpToDate_ = false;
    int32_t loadingLooks_ = 0;
    int32_t quietLooks_ = 0;
    int32_t tries_ = 0;
};

constexpr int32_t notChosen = 0;

const GameGraphics::Field GameGraphics::fields[] = {
    {.place = 0xc64, .kind = Kind::Number, .choice = shadows, .from = 1, .less = 1},
    {.place = 0xd70, .kind = Kind::Number, .choice = shadows, .from = 2, .less = 0}, /* their soft edges */
    {.place = 0xd54, .kind = Kind::Byte, .choice = shadows, .from = 2, .less = 0},   /* and two that are ray traced */
    {.place = 0xd55, .kind = Kind::Byte, .choice = shadows, .from = 2, .less = 0},
    {.place = 0xc88, .kind = Kind::Number, .choice = reflections, .from = 1, .less = 0},
    {.place = 0xda4, .kind = Kind::Number, .choice = fog, .from = 1, .less = 0}, /* the light in it */
    {.place = 0xda8, .kind = Kind::Number, .choice = fog, .from = 1, .less = 0},
    {.place = ratePlace, .kind = Kind::Number, .choice = notChosen, .from = 1, .less = 0}, /* follows 60 FPS */
};

GameGraphics gameGraphics;

/* --- The draw distance ----------------------------------------------------------------------- */

constexpr float distances[] = {1.0F, 1.25F, 1.5F, 0.75F, 0.5F};
constexpr const char *distanceNames[] = {"Normal", "125%", "150%", "75%", "50%", nullptr};
static_assert(count(distanceNames) == count(distances) + 1);

float normalDistance; /* 0 while the game has its own */

void updateDistance() {
    const uintptr_t place = menu::addresses::drawDistance.get();
    if (drawDistance == 0) {
        if (normalDistance != 0.0F) {
            memory::write<float>(place, normalDistance);
            normalDistance = 0.0F;
        }
        return;
    }
    if (normalDistance == 0.0F) {
        const auto now = memory::read<float>(place);
        if (now < 0.3F || now > 3.0F) {
            return; /* not what is expected there */
        }
        normalDistance = now;
    }
    const float distance = normalDistance * distances[drawDistance];
    if (memory::read<float>(place) != distance) {
        memory::write<float>(place, distance);
    }
}

/* --- The page -------------------------------------------------------------------------------- */

void init() {
    frameLimit = {};
    gameGraphics.reset();
    normalDistance = 0.0F;
    rateUses = 0;
    scaleUses = 0;
}

void frame() {
    if (areKnown(frameNeeds)) {
        if (sixtyFrames) {
            frameLimit.raise();
        } else {
            frameLimit.lower();
        }
    }
    if (pictureSize != 0) {
        scaleHook.install();
    }
    if (menu::addresses::gameSettings.isKnown()) {
        gameGraphics.update();
    }
    if (menu::addresses::drawDistance.isKnown()) {
        updateDistance();
    }
}

void changeGraphics() {
    gameGraphics.changed();
}

/* --- What came of it ------------------------------------------------------------------------- */

void writeRate(TextWriter &out) {
    const auto time = memory::read<uint32_t>(menu::addresses::frameTime.get());
    out.append(frameRateNow(), " FPS, limit ", time != 0 ? (1'000'000 + (time / 2)) / time : 0);
    out.append(", shown ", memory::read<uint8_t>(menu::addresses::frameLockUsed.get()), "x");
}

void writeUses(TextWriter &out, uint32_t uses) {
    out.append("in, used ", uses, uses == 1 ? " time" : " times");
}

void writeRateHooks(TextWriter &out) {
    int32_t placed = 0;
    int32_t refused = 0;
    for (const CodeHook &hook : rateHooks) {
        placed += hook.isInstalled() ? 1 : 0;
        refused += hook.isRefused() ? 1 : 0;
    }
    if (frameLimit.isStrange) {
        out.append("other times in the game");
    } else if (refused != 0) {
        out.append(refused, " of ", count(rateHooks), " refused");
    } else if (placed == count(rateHooks)) {
        writeUses(out, __atomic_load_n(&rateUses, __ATOMIC_RELAXED));
    } else {
        out.append(sixtyFrames ? "waiting" : "off");
    }
}

void writeScaleHook(TextWriter &out) {
    if (scaleHook.isRefused()) {
        out.append("refused");
    } else if (scaleHook.isInstalled()) {
        writeUses(out, __atomic_load_n(&scaleUses, __ATOMIC_RELAXED));
    } else {
        out.append(pictureSize != 0 ? "waiting" : "off");
    }
}

constexpr const char *shadowNames[] = {"Normal", "Low", "Lowest", nullptr};
constexpr const char *lowNames[] = {"Normal", "Low", nullptr};

constexpr Setting settings[] = {
    {"sixty_fps", sixtyFrames, false},           {"picture_size", pictureSize, sizeNames, 0},
    {"shadow_quality", shadows, shadowNames, 0}, {"reflection_quality", reflections, lowNames, 0},
    {"fog_quality", fog, lowNames, 0},           {"draw_distance", drawDistance, distanceNames, 0},
};

constexpr Item items[] = {
    Section("Frame rate"),
    Toggle("60 FPS", sixtyFrames)
        .onChange(changeGraphics)
        .needs(frameNeeds)
        .about("Up to twice as many pictures a second. Switch it off to crack a safe or hotwire a car"),
    Section("Helps to reach 60"),
    Choice("Picture size", pictureSize, sizeNames)
        .needs(needs<menu::addresses::pictureScale>)
        .about("The game draws a smaller picture and scales it up. Not on a PS5 Pro"),
    Choice("Shadows", shadows, shadowNames)
        .onChange(changeGraphics)
        .needs(needs<menu::addresses::gameSettings>)
        .about("Low has coarser ones; Lowest also leaves out soft edges and ray tracing"),
    Choice("Reflections", reflections, lowNames)
        .onChange(changeGraphics)
        .needs(needs<menu::addresses::gameSettings>)
        .about("Low makes those in water, windows and cars coarser"),
    Choice("Fog & light beams", fog, lowNames)
        .onChange(changeGraphics)
        .needs(needs<menu::addresses::gameSettings>)
        .about("Low draws less detail in fog and in the light that falls through it"),
    Choice("Draw distance", drawDistance, distanceNames)
        .needs(needs<menu::addresses::drawDistance>)
        .about("From how far away things have all their detail. More looks better but costs frames"),
    Section("The game's settings"),
    Toggle("Vexx tab in the settings", gameTabWanted)
        .about("Shows these and other rows in the pause menu, under Settings"),
    Section("Not working? Send a photo of these"),
    Info("Speed", writeRate).needs(frameNeeds),
    Info("60 FPS", writeRateHooks).needs(frameNeeds),
    Info("Picture size", writeScaleHook).needs(needs<menu::addresses::pictureScale>),
    Info("Graphics", [](TextWriter &out) { gameGraphics.write(out); }).needs(needs<menu::addresses::gameSettings>),
    Info("Vexx tab", writeSettingsTab),
};

} // namespace

const Feature graphicsFeature = {.settings = settings, .init = init, .frame = frame};

const Page graphicsPage = {.title = "Frame Rate & Graphics", .items = items};
