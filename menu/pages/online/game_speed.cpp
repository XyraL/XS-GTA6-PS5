#include "online/game_speed.hpp"

#include "common/real_time.hpp"
#include "common/slow_motion.hpp"

#include "ol/ol.hpp"

using namespace ol;

/*
 * The speed that scripts ask for is one number of the game, and what the weapon wheel asks for is another one beside
 * it. The slowest counts. Nothing tells where they are, so this finds them: it asks for a speed that nobody else would
 * ask for and that nobody can notice, and looks for that number. What falls below 1 beside it while the game is slower
 * is what has to stay at 1.
 */

namespace {

constexpr float normal = 1.0F;
constexpr float slow = 0.98F; /* less than any of the marks */
constexpr float marks[] = {0.9971F, 0.9983F};
constexpr int32_t settleFrames = 6; /* until the game has taken over what it was asked for */

/* How fast the game goes, over the last frames. */
class Speed {
  public:
    void update() {
        const float real = clock_.passed();
        const auto game = natives::frameTime.call<float>();
        if (real <= 0.0F) { /* the first frame, or one after a pause */
            return;
        }
        real_[next_] = real;
        game_[next_] = game;
        next_ = (next_ + 1) % size;
        frames_ += frames_ < size ? 1 : 0;
    }

    /* 1 until it is known. */
    [[nodiscard]] float now() const {
        float real = 0.0F;
        float game = 0.0F;
        for (int32_t i = 0; i < size; i++) {
            real += real_[i];
            game += game_[i];
        }
        return frames_ == size && real > 0.0F ? game / real : normal;
    }

  private:
    static constexpr int32_t size = 6;

    RealTime clock_;
    float real_[size] = {};
    float game_[size] = {};
    int32_t next_ = 0;
    int32_t frames_ = 0;
};

/* Places of numbers in the game. */
template <int32_t most> class Places {
  public:
    void add(uintptr_t place) {
        if (size_ < most) {
            all_[size_++] = place;
        }
    }

    /* Forgets the others. */
    template <typename Fits> void keep(const Fits &fits) {
        int32_t kept = 0;
        for (int32_t i = 0; i < size_; i++) {
            if (fits(memory::read<float>(all_[i]))) {
                all_[kept++] = all_[i];
            }
        }
        size_ = kept;
    }

    void clear() { size_ = 0; }
    [[nodiscard]] int32_t size() const { return size_; }
    [[nodiscard]] const uintptr_t *begin() const { return all_; }
    [[nodiscard]] const uintptr_t *end() const { return all_ + size_; }

  private:
    uintptr_t all_[most] = {};
    int32_t size_ = 0;
};

/* Goes through the numbers that the game has in its own file, a part in each frame. */
class Search {
  public:
    void restart() { *this = {}; }
    [[nodiscard]] bool isDone() const { return range_ == count(ranges); }

    /* It can stop after those that are near. */
    [[nodiscard]] bool hasLookedNear() const { return range_ > 0; }

    template <typename Fits, int32_t most> void look(const Fits &fits, Places<most> &found) {
        for (int32_t i = 0; i < partsAtOnce && !isDone(); i++) {
            const auto &[before, after] = ranges[range_];
            const uintptr_t from = menu::addresses::frameShortest.get() - before + done_;
            const uintptr_t left = before + after - done_;
            const uintptr_t size = left < part ? left : part;
            if (memory::isMapped(from, size)) {
                const auto *const numbers = reinterpret_cast<const float *>(from);
                for (uintptr_t k = 0; k < size / sizeof *numbers; k++) {
                    if (fits(numbers[k])) {
                        found.add(from + (k * sizeof *numbers));
                    }
                }
            }
            done_ += size;
            if (size == left) {
                range_++;
                done_ = 0;
                return;
            }
        }
    }

  private:
    struct Range {
        uintptr_t before; /* in bytes, of the shortest time that a picture takes */
        uintptr_t after;
    };

    static constexpr uintptr_t part = 0x100000;
    static constexpr int32_t partsAtOnce = 2; /* what a frame has the time for */
    static constexpr Range ranges[] = {
        {.before = 0x8000, .after = 0x8000},
        {.before = 0, .after = 0x4000000},
        {.before = 0x1000000, .after = 0},
    };

    int32_t range_ = 0;
    uintptr_t done_ = 0; /* of the range */
};

/* For a game that has what slows it down somewhere else: looks for numbers that are 1 at the normal speed, and the
 * speed of the game whenever that is slower. They have to be so twice. */
class Hunt {
  public:
    /* In each frame in which the game is slower. True when what is left is what slows it down. */
    bool whileSlow(float speed) {
        const auto isSpeed = [speed](float number) {
            constexpr float near = 0.04F;
            return number > speed * (1.0F - near) && number < speed * (1.0F + near);
        };
        if (!search_.isDone()) {
            search_.look(isSpeed, found_);
            isSlow_ = true;
        } else if (isSure_) {
            found_.keep(isSpeed);
            isSure_ = false;
            if (found_.size() > 0) {
                return true;
            }
            search_.restart();
        }
        return false;
    }

    /* In each frame at the normal speed. */
    void whileNormal() {
        if (!isSlow_) {
            return;
        }
        isSlow_ = false;
        found_.keep([](float number) { return number == normal; });
        isSure_ = search_.isDone() && found_.size() > 0;
        if (search_.isDone() && !isSure_) {
            search_.restart();
        }
    }

    [[nodiscard]] const auto &found() const { return found_; }

    void stop() {
        found_.clear();
        search_.restart();
        isSure_ = false;
        isSlow_ = false;
    }

  private:
    Search search_;
    Places<1024> found_;
    bool isSlow_ = false; /* since the last time at the normal speed */
    bool isSure_ = false; /* once more, and it is */
};

/* A number that is 1 at the normal speed, most of them beside the one of the scripts. */
struct Neighbor {
    uintptr_t place = 0;
    int32_t slowFrames = 0; /* one after the other */
    bool isHeld = false;
};

class SpeedKeeper {
  public:
    void update(float scale) {
        speed_.update();
        slowMotion::share(scale);
        if (step_ == Step::Failed ||
            !areKnown(needs<menu::natives::timeScale, natives::frameTime, menu::addresses::frameShortest>)) {
            return;
        }
        if (step_ == Step::Watch) {
            watch(scale);
            return;
        }
        if (scale != scale_) { /* the marks are parts of it */
            scale_ = scale;
            go(Step::Wait);
        }
        find();
    }

    void forget() {
        if (step_ != Step::Watch) { /* what was found stays where it is */
            go(Step::Wait);
        }
        speed_ = {};
    }

  private:
    enum class Step : uint8_t { Wait, Mark, Search, Check, Return, Watch, Failed };

    void go(Step step) {
        step_ = step;
        frames_ = 0;
    }

    /* Nothing else slows the game down right now. */
    [[nodiscard]] bool isSteady() const { return speed_.now() > scale_ * slow; }

    /* A place that is found has the first mark, then the second one, and then the normal speed again. */
    void find() {
        constexpr int32_t calmFrames = 90;
        frames_++;
        switch (step_) {
        case Step::Wait:
            frames_ = isSteady() ? frames_ : 0;
            if (frames_ > calmFrames) {
                search_.restart();
                places_.clear();
                go(Step::Mark);
            }
            break;
        case Step::Mark:
            slowMotion::share(scale_ * marks[0]);
            if (frames_ > settleFrames) {
                go(Step::Search);
            }
            break;
        case Step::Search:
            slowMotion::share(scale_ * marks[0]);
            search_.look([this](float number) { return number == scale_ * marks[0]; }, places_);
            if (search_.isDone() || (search_.hasLookedNear() && places_.size() > 0)) {
                go(Step::Check);
            }
            break;
        case Step::Check:
            slowMotion::share(scale_ * marks[1]);
            if (frames_ > settleFrames) {
                places_.keep([this](float number) { return number == scale_ * marks[1]; });
                go(Step::Return);
            }
            break;
        default: /* what stands beside them has to be seen at the normal speed */
            if (frames_ > settleFrames && isSteady()) {
                places_.keep([this](float number) { return number == scale_; });
                finish();
            }
            break;
        }
    }

    void finish() {
        constexpr int32_t mostTries = 3;
        if (places_.size() > 0) {
            listNeighbors();
            go(Step::Watch);
            char text[96];
            log(TextWriter(text)
                    .append("[link] game speed: ", places_.size(), " places, ", neighborCount_, " beside them")
                    .text());
            return;
        }
        tries_++;
        go(tries_ < mostTries ? Step::Wait : Step::Failed);
        if (step_ == Step::Failed) {
            log("[link] game speed: not found");
        }
    }

    [[nodiscard]] bool isKnown(uintptr_t place) const {
        for (const uintptr_t known : places_) {
            if (known == place) {
                return true;
            }
        }
        for (int32_t i = 0; i < neighborCount_; i++) {
            if (neighbors_[i].place == place) {
                return true;
            }
        }
        return false;
    }

    void listNeighbors() {
        constexpr uintptr_t reach = 0x80; /* bytes */
        neighborCount_ = 0;
        for (const uintptr_t found : places_) {
            for (uintptr_t place = found - reach; place <= found + reach; place += sizeof(float)) {
                if (neighborCount_ < mostNeighbors && memory::read<float>(place) == normal && !isKnown(place)) {
                    neighbors_[neighborCount_++] = {.place = place};
                }
            }
        }
    }

    void watch(float scale) {
        for (const uintptr_t place : places_) {
            memory::hold(place, scale);
        }
        const float speed = speed_.now();
        for (int32_t i = 0; i < neighborCount_; i++) {
            Neighbor &one = neighbors_[i];
            if (!one.isHeld && isSlowing(one, speed < scale * slow)) {
                one.isHeld = true;
                tell(one, speed);
            }
            if (one.isHeld) {
                memory::hold(one.place, normal);
            }
        }
        tellResult(speed);
        lookElsewhere(speed, speed < scale * slow);
    }

    /* Right away when the game is slower too, as then it is clear what the number is for. */
    static bool isSlowing(Neighbor &one, bool isGameSlow) {
        constexpr int32_t enough = 2;
        constexpr int32_t enoughAlone = 15;
        const auto now = memory::read<float>(one.place);
        one.slowFrames = now > 0.0F && now < slow ? one.slowFrames + 1 : 0;
        return one.slowFrames >= (isGameSlow ? enough : enoughAlone);
    }

    void tell(const Neighbor &one, float speed) {
        const auto percent = [](float part) { return static_cast<int32_t>(part * 100.0F); };
        char text[128];
        const auto from = static_cast<int64_t>(one.place - menu::addresses::frameShortest.get());
        log(TextWriter(text)
                .append("[link] game speed: ", percent(memory::read<float>(one.place)), " % wanted at ", from)
                .append(", ran at ", percent(speed), " %, held")
                .text());
        sinceHeld_ = 1;
    }

    /* So that the log says whether it helped. */
    void tellResult(float speed) {
        constexpr int32_t later = 30; /* frames */
        if (sinceHeld_ == 0 || sinceHeld_++ < later) {
            return;
        }
        sinceHeld_ = 0;
        char text[64];
        log(TextWriter(text)
                .append("[link] game speed: runs at ", static_cast<int32_t>(speed * 100.0F), " % now")
                .text());
    }

    /* For when the game is slow for a while and nothing that is held is the reason. */
    void lookElsewhere(float speed, bool isSlow) {
        constexpr int32_t steady = 10;
        slowFrames_ = isSlow && sinceHeld_ == 0 ? slowFrames_ + 1 : 0;
        normalFrames_ = isSlow ? 0 : normalFrames_ + 1;
        if (normalFrames_ > steady) {
            hunt_.whileNormal();
        }
        if (slowFrames_ <= steady) {
            return;
        }
        if (!hasToldMissing_) {
            hasToldMissing_ = true;
            log("[link] game speed: slow, and nothing beside them says so");
        }
        if (hunt_.whileSlow(speed)) {
            for (const uintptr_t place : hunt_.found()) {
                if (neighborCount_ < mostNeighbors && !isKnown(place)) {
                    neighbors_[neighborCount_++] = {.place = place, .isHeld = true};
                    tell(neighbors_[neighborCount_ - 1], speed);
                }
            }
            hunt_.stop();
        }
    }

    static constexpr int32_t mostNeighbors = 24;

    Speed speed_;
    Search search_;
    Places<8> places_; /* of the speed that scripts ask for */
    Hunt hunt_;
    Step step_ = Step::Wait;
    float scale_ = normal;
    int32_t frames_ = 0; /* in this step */
    int32_t tries_ = 0;
    Neighbor neighbors_[mostNeighbors];
    int32_t neighborCount_ = 0;
    int32_t sinceHeld_ = 0; /* frames, or 0 */
    int32_t slowFrames_ = 0;
    int32_t normalFrames_ = 0;
    bool hasToldMissing_ = false;
};

SpeedKeeper keeper;

} // namespace

namespace lan {

void keepGameSpeed(float scale) {
    keeper.update(scale);
}

void forgetGameSpeed() {
    keeper.forget();
}

} // namespace lan
