#include "misc/drone.hpp"

#include "common/fixed_list.hpp"
#include "common/screen_box.hpp"
#include "misc/misc.hpp"
#include "misc/script_camera.hpp"
#include "originals/originals.hpp"

using namespace ol;

namespace drone {

bool isOn;

namespace {

int32_t controls;
int32_t fastest; /* metres per second */
bool hasBombs;
bool explodes;
int32_t load;

constexpr const char *controlNames[] = {"Easy", "FPV (acro)", nullptr};
constexpr int32_t acro = 1;
constexpr IntRange speedRange = {.min = 10, .max = 80, .step = 5, .initial = 30};

constexpr const char *loadNames[] = {"Grenade", "Rocket", "Molotov", "Plane crash", "Firework", nullptr};
constexpr ExplosionKind loads[] = {ExplosionKind::Grenade, ExplosionKind::Rocket, ExplosionKind::Molotov,
                                   ExplosionKind::Plane, ExplosionKind::Firework};
static_assert(count(loadNames) == count(loads) + 1, "one name for each load");

void explode(const Vec3 &place) {
    explodeByNobodyAt(place, loads[load], 1.0F);
}

/* --- Bombs ------------------------------------------------------------------------------------- */

struct Bomb {
    Vec3 place;
    Vec3 velocity;
    float age = 0.0F; /* seconds */
};

FixedList<Bomb, 8> bombs;

/* Returns false when it is gone. */
bool fall(Bomb &bomb) {
    constexpr float longest = 15.0F; /* seconds; there may be no ground loaded */
    constexpr float size = 14.0F;
    const float seconds = frameSeconds();
    bomb.age += seconds;
    bomb.velocity.z -= gravity * seconds;
    const Vec3 next = bomb.place + (bomb.velocity * seconds);
    RayEnd end;
    if (castRay(bomb.place, next, RayKind::Everything, Player::current(), end) && end.hit) {
        explode(end.position);
        return false;
    }
    bomb.place = next;
    ScreenPoint point;
    if (areKnown(needs<screenBoxNeeds>) && findPoint(bomb.place, point)) {
        drawDot(point, size, originals::red);
    }
    return bomb.age < longest;
}

void updateBombs() {
    for (int32_t i = bombs.size() - 1; i >= 0; i--) {
        if (!fall(bombs[i])) {
            bombs.remove(i);
        }
    }
}

/* --- The drone --------------------------------------------------------------------------------- */

Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

/* Around an axis that is one metre long. */
Vec3 turned(const Vec3 &v, const Vec3 &axis, float angle) {
    const float c = cos(angle);
    return (v * c) + (cross(axis, v) * sin(angle)) + (axis * (axis.dot(v) * (1.0F - c)));
}

/* The angle whose sine and cosine are in this relation. */
float angleOf(float sine, float cosine) {
    return headingOf(-sine, cosine);
}

enum class Ending : uint8_t { None, Home, GoThere };

class Drone {
  public:
    void start(const Vec3 &player, float yaw) {
        constexpr Vec3 above = {.z = 2.5F};
        place_ = player + above;
        velocity_ = {};
        yaw_ = yaw;
        pitch_ = 0.0F;
        lean_ = 0.0F;
        forward_ = {.x = -sin(yaw), .y = cos(yaw)};
        right_ = {.x = cos(yaw), .y = sin(yaw)};
        ending_ = Ending::None;
        reload_ = 0.0F;
    }

    bool update(float seconds, Pose &pose) {
        if (!isMenuOpen()) { /* or else it hovers */
            readButtons(seconds);
            if (controls == acro) {
                flyAcro(seconds);
            } else {
                flyEasy(seconds);
            }
        } else {
            velocity_ = {};
        }
        if (ending_ != Ending::None || !move(seconds)) {
            return false;
        }
        pose = controls == acro ? acroPose() : Pose{.place = place_, .pitch = pitch_, .yaw = yaw_, .roll = lean_};
        show();
        return true;
    }

    [[nodiscard]] Ending ending() const { return ending_; }
    [[nodiscard]] const Vec3 &place() const { return place_; }

  private:
    void readButtons(float seconds) {
        constexpr float betweenBombs = 0.35F; /* seconds */
        constexpr Vec3 below = {.z = -0.6F};
        const Input &input = padInput();
        reload_ -= seconds;
        if (input.isPressed(buttons::circle)) {
            ending_ = Ending::Home;
        } else if (input.isPressed(buttons::square)) {
            ending_ = Ending::GoThere;
        } else if (hasBombs && input.isHeld(buttons::r2) && reload_ <= 0.0F) {
            bombs.add({.place = place_ + below, .velocity = velocity_});
            reload_ = betweenBombs;
        }
    }

    /* Moves where the stick points and leans into it, but stays upright by itself. */
    void flyEasy(float seconds) {
        constexpr float turnSpeed = 130.0F * degree; /* per second */
        constexpr float steepest = 80.0F * degree;
        constexpr float mostLean = 24.0F * degree;
        constexpr float answers = 2.6F; /* how fast it takes a new speed */
        const Input &input = padInput();
        yaw_ = withinTurn(yaw_ - (tilt(input.rightStick.x) * turnSpeed * seconds));
        pitch_ = clamp(pitch_ - (tilt(input.rightStick.y) * turnSpeed * seconds), -steepest, steepest);
        const Vec3 ahead = {.x = -sin(yaw_), .y = cos(yaw_)};
        const Vec3 side = {.x = cos(yaw_), .y = sin(yaw_)};
        const Vec3 look = (ahead * cos(pitch_)) + Vec3{.z = sin(pitch_)};
        Vec3 wanted = (look * -tilt(input.leftStick.y)) + (side * tilt(input.leftStick.x));
        wanted.z += (input.isHeld(buttons::r1) ? 0.6F : 0.0F) - (input.isHeld(buttons::l1) ? 0.6F : 0.0F);
        const float speed = static_cast<float>(fastest) * (input.isHeld(buttons::l3) ? 1.6F : 1.0F);
        const float share = clamp(answers * seconds, 0.0F, 1.0F);
        velocity_ += ((wanted * speed) - velocity_) * share;
        const float leaning = clamp(tilt(input.leftStick.x) + (0.6F * tilt(input.rightStick.x)), -1.0F, 1.0F);
        lean_ += ((leaning * mostLean) - lean_) * share;
    }

    /* As a real one: the left stick is the throttle and turns, the right one pitches and rolls, and nothing levels it.
     * In the middle the throttle carries the drone while it is level. */
    void flyAcro(float seconds) {
        constexpr float rate = 260.0F * degree; /* per second */
        constexpr float yawRate = 150.0F * degree;
        constexpr float mostThrust = 2.8F * gravity;
        constexpr float drag = 0.35F;
        const Input &input = padInput();
        const Vec3 up = cross(right_, forward_);
        const float pitch = tilt(input.rightStick.y) * rate * seconds; /* forward is nose down */
        const float roll = tilt(input.rightStick.x) * rate * seconds;
        const float yaw = -tilt(input.leftStick.x) * yawRate * seconds;
        forward_ = turned(turned(forward_, right_, pitch), up, yaw);
        right_ = turned(turned(right_, forward_, roll), up, yaw);
        forward_ = forward_.normalized();
        right_ = (right_ - (forward_ * forward_.dot(right_))).normalized();

        const float stick = -tilt(input.leftStick.y);
        const float thrust = gravity * (stick < 0.0F ? 1.0F + stick : 1.0F) +
                             (stick > 0.0F ? stick * (mostThrust - gravity) : 0.0F);
        velocity_ += ((cross(right_, forward_) * thrust) - Vec3{.z = gravity}) * seconds;
        velocity_ -= velocity_ * clamp(drag * seconds, 0.0F, 1.0F);
        const auto most = static_cast<float>(fastest);
        if (velocity_.length() > most) {
            velocity_ = velocity_.normalized() * most;
        }
    }

    /* Its camera looks up a bit, as the drone flies nose down. */
    [[nodiscard]] Pose acroPose() const {
        constexpr float cameraUp = 18.0F * degree;
        const Vec3 look = turned(forward_, right_, cameraUp);
        const float yaw = headingOf(look.x, look.y);
        const Vec3 levelRight = {.x = cos(yaw), .y = sin(yaw)};
        const Vec3 levelUp = cross(levelRight, look);
        return {
            .place = place_,
            .pitch = angleOf(look.z, look.horizontalLength()),
            .yaw = yaw,
            .roll = angleOf(-right_.dot(levelUp), right_.dot(levelRight)),
        };
    }

    /* Returns false when it crashed. */
    bool move(float seconds) {
        constexpr float size = 0.35F; /* metres */
        constexpr float bounce = 0.35F;
        const Vec3 step = velocity_ * seconds;
        if (step.lengthSquared() <= 0.0F) {
            return true;
        }
        RayEnd wall;
        const Vec3 way = step.normalized();
        const RayKind kind = explodes ? RayKind::Everything : RayKind::Solid;
        if (!castRay(place_, place_ + step + (way * size), kind, Player::current(), wall) || !wall.hit) {
            place_ += step;
            return true;
        }
        if (explodes) {
            explode(wall.position);
            ending_ = Ending::Home;
            return false;
        }
        velocity_ = velocity_ * -bounce;
        return true;
    }

    void show() const {
        constexpr float kilometresPerHour = 3.6F;
        constexpr ScreenPoint middle = {.x = 0.5F, .y = 0.5F};
        const Vec3 player = Player::current().position();
        char big[24];
        char small[96];
        TextWriter(big).append(static_cast<int32_t>(velocity_.length() * kilometresPerHour), " km/h");
        TextWriter out(small);
        out.append("   ", static_cast<int32_t>(place_.distance(player)), " m away");
        out.append(hasBombs ? "   R2 bomb" : "", "   Circle home   Square go there");
        originals::showLine(big, explodes ? originals::red : originals::white, small);
        if (areKnown(needs<screenBoxNeeds>)) {
            constexpr float ring = 0.018F;
            drawCircle(middle, ring, explodes || hasBombs ? originals::red : originals::white, 3.0F);
            drawDot(middle, 6.0F, originals::white);
        }
    }

    Vec3 place_;
    Vec3 velocity_;
    float yaw_ = 0.0F; /* these three are for the easy way */
    float pitch_ = 0.0F;
    float lean_ = 0.0F;
    Vec3 forward_; /* these two for the other one */
    Vec3 right_;
    float reload_ = 0.0F;
    Ending ending_ = Ending::None;
};

Drone flying;

constexpr uint32_t usedButtons = buttons::r2 | buttons::l2 | buttons::r1 | buttons::l1 | buttons::l3 | buttons::circle |
                                 buttons::square | buttons::triangle | buttons::cross;

} // namespace

void start(const Vec3 &player, float yaw) {
    flying.start(player, yaw);
}

/* The player stands still, but would still shoot. */
bool fly(float seconds, Pose &pose) {
    hideWhileHeld(usedButtons, usedButtons);
    return flying.update(seconds, pose);
}

void land() {
    hideWhileHeld(0, 0);
}

void afterFlight() {
    if (flying.ending() == Ending::GoThere) {
        Player::teleport(flying.place(), Arrival::Ground);
    }
}

namespace {

constexpr Setting settings[] = {
    {"drone_controls", controls, controlNames, 0},
    {"drone_speed", fastest, speedRange},
    {"drone_bombs", hasBombs, false},
    {"drone_explodes", explodes, false},
    {"drone_load", load, loadNames, 0},
};

constexpr const OffsetId *droneNeeds =
    needs<cameraNeeds, menu::natives::cameraSetRotation, natives::sceneFocus, natives::entityFreeze, rayNeeds>;

constexpr Item items[] = {
    Toggle("Fly the drone", isOn)
        .icon(icons::helicopter)
        .onChange(chooseView)
        .needs(droneNeeds)
        .about("It starts above you, and you stay where you are; Circle brings you back"),
    Choice("Controls", controls, controlNames)
        .about("Easy: sticks move and look, R1 up, L1 down, L3 fast; FPV: as a real racing drone"),
    Number("Top speed", fastest, speedRange, " m/s"),
    Section("Attack drone"),
    Toggle("Bombs (R2)", hasBombs).icon(icons::bomb).needs(needs<rayNeeds, natives::explosion>).about(
        "They fall from the drone and go off where they land; nobody blames you"),
    Toggle("Explodes when it hits something", explodes)
        .needs(needs<rayNeeds, natives::explosion>)
        .about("Fly it into a target; the flight ends there, and you are back with yourself"),
    Choice("What it carries", load, loadNames).withoutPosition(),
};

} // namespace

} // namespace drone

const Feature droneFeature = {
    .settings = drone::settings,
    .init =
        [] {
            drone::isOn = false;
            drone::bombs.clear();
        },
    .frame = drone::updateBombs,
};

const Page dronePage = {.title = "FPV & attack drone", .items = drone::items};
