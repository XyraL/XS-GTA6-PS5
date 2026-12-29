#include "common/screen_box.hpp"
#include "misc/drone.hpp"
#include "originals/originals.hpp"
#include "xyral/powers.hpp"

using namespace ol;

namespace rewinding {

bool isOn;
int32_t button;
int32_t speed;
const char *const buttonNames[] = {"L3 + R3", "Touchpad", "L3", "D-pad Down", nullptr};
constexpr IntRange speedRange = {.min = 1, .max = 4, .step = 1, .initial = 2};

namespace {

constexpr uint32_t buttonMasks[] = {buttons::l3 | buttons::r3, buttons::touchpad, buttons::l3, buttons::padDown};
static_assert(count(buttonNames) == count(buttonMasks) + 1, "one name for each");

/* How the player was at one moment. */
struct Moment {
    Entity body; /* the player, or the vehicle they were in */
    Vec3 place;
    Vec3 velocity;
    Vec3 forward;
    Vec3 right;
    int32_t health = 0;
    float seconds = 0.0F; /* since the one before */
};

/* The last ten seconds, the newest at the end. */
class Past {
  public:
    void add(const Moment &moment) {
        while (size_ == most || (size_ > 0 && seconds_ > longest)) {
            seconds_ -= moments_[first_].seconds;
            first_ = (first_ + 1) % most;
            size_--;
        }
        moments_[(first_ + size_) % most] = moment;
        seconds_ += moment.seconds;
        size_++;
    }

    [[nodiscard]] bool isEmpty() const { return size_ == 0; }
    [[nodiscard]] const Moment &last() const { return moments_[(first_ + size_ - 1) % most]; }
    void dropLast() {
        seconds_ -= last().seconds;
        size_--;
    }
    void clear() {
        size_ = 0;
        seconds_ = 0.0F;
    }
    [[nodiscard]] int32_t size() const { return size_; }
    [[nodiscard]] float seconds() const { return seconds_; }

  private:
    static constexpr int32_t most = 640; /* one in each frame, at 60 in a second */
    static constexpr float longest = 10.0F;

    Moment moments_[most];
    float seconds_ = 0.0F; /* of all of them */
    int32_t first_ = 0;
    int32_t size_ = 0;
};

Past past;
bool isRewinding;

Entity bodyOf(const Player &player) {
    const Vehicle vehicle = player.vehicle();
    return vehicle ? Entity(vehicle) : Entity(player);
}

float turnBetween(float from, float to) {
    const float turn = withinTurn(to - from);
    return turn > pi ? turn - fullTurn : turn;
}

/* A vehicle cannot be put at an angle, but it can be made to spin there. */
void turnTo(const Entity &body, const Moment &moment, float seconds) {
    constexpr float share = 0.6F; /* of the way in each frame, so that it does not swing */
    const Vec3 forward = body.forward();
    const Vec3 right = body.right();
    if (!body.asVehicle()) {
        menu::natives::entitySetHeading.call(body, headingOf(moment.forward.x, moment.forward.y) / degree);
        return;
    }
    if (seconds <= 0.0F) {
        return;
    }
    const float gain = share / seconds;
    const float yaw =
        turnBetween(headingOf(forward.x, forward.y), headingOf(moment.forward.x, moment.forward.y)) * gain;
    const float pitch = (moment.forward.z - forward.z) * gain;
    const float roll = (right.z - moment.right.z) * gain;
    constexpr float fastest = 12.0F; /* radians per second */
    body.setSpin(clamp(pitch, -fastest, fastest), clamp(roll, -fastest, fastest), clamp(yaw, -fastest, fastest));
}

void remember(const Player &player) {
    constexpr float jump = 25.0F; /* metres in one frame: a teleport, and not the way back */
    const Entity body = bodyOf(player);
    const Moment now = {
        .body = body,
        .place = body.position(),
        .velocity = body.velocity(),
        .forward = body.forward(),
        .right = body.right(),
        .health = player.health(),
        .seconds = frameSeconds(),
    };
    if (!past.isEmpty() && past.last().place.distance(now.place) > jump) {
        past.clear();
    }
    past.add(now);
}

void show(float left) {
    constexpr ScreenBox whole = {.left = 0.0F, .top = 0.0F, .right = 1.0F, .bottom = 1.0F};
    constexpr uint32_t blue = 0x3A78FF;
    constexpr int32_t alpha = 34;
    if (areKnown(needs<screenBoxNeeds>)) {
        fillBox(whole, blue, alpha);
    }
    char seconds[32];
    const auto tenths = static_cast<int32_t>(left * 10.0F);
    TextWriter(seconds).append("   ", tenths / 10, ".", tenths % 10, " s left");
    originals::showLine("REWIND", originals::white, seconds);
}

/* Returns false when there is nothing left, or the player has changed vehicles since. */
bool goBack(const Player &player) {
    float left = frameSeconds() * static_cast<float>(speed);
    const float seconds = frameSeconds();
    if (past.isEmpty()) {
        return false;
    }
    Moment moment = past.last();
    while (left > 0.0F && past.size() > 1) {
        left -= moment.seconds;
        past.dropLast();
        moment = past.last();
    }
    const Entity body = bodyOf(player);
    if (moment.body != body) {
        past.clear();
        return false;
    }
    body.setPosition(moment.place);
    turnTo(body, moment, seconds);
    body.setVelocity(moment.velocity); /* so that it goes on from there when the button is let go */
    if (moment.health > player.health() && player.isAlive()) {
        natives::entitySetHealth.call(player, moment.health, 0);
    }
    show(past.seconds());
    return past.size() > 1;
}

bool isButtonHeld() {
    const uint32_t mask = buttonMasks[button];
    return (padInput().held & mask) == mask && !isMenuOpen();
}

void frame() {
    const Player player = Player::current();
    if (!isOn || !player || !player.isAlive() || drone::isOn || Player::isTeleporting()) {
        past.clear();
        isRewinding = false;
        return;
    }
    const bool isHeld = isButtonHeld();
    if (isHeld && (isRewinding || !past.isEmpty())) {
        /* At the start of the time it stays there until the button is let go. */
        isRewinding = true;
        goBack(player);
        return;
    }
    isRewinding = false;
    remember(player);
}

constexpr Setting settings[] = {
    {"rewind", isOn, false},
    {"rewind_button", button, buttonNames, 0},
    {"rewind_speed", speed, speedRange},
};

} // namespace

} // namespace rewinding

const Feature rewindFeature = {
    .settings = rewinding::settings,
    .init = [] { rewinding::past.clear(); },
    .frame = rewinding::frame,
};
