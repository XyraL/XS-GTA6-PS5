#include "common/fixed_list.hpp"
#include "common/map_mark.hpp"
#include "common/real_time.hpp"
#include "common/screen_box.hpp"
#include "common/second_press.hpp"
#include "xyral/xyral.hpp"

using namespace ol;

namespace {

/* --- What can stand on a track --------------------------------------------------------------- */

struct Piece {
    const char *name;
    uint64_t model;
};

/* A saved track has their places in this list, so new ones only go at its end. */
constexpr Piece pieces[] = {
    {.name = "Bike ramp", .model = hashOf("prop_am_bike_ramp_01a")},
    {.name = "Bowling ramp", .model = hashOf("prop_am_bowling_ramp_01a")},
    {.name = "Container", .model = hashOf("prop_am_container_01a")},
    {.name = "Traffic cone", .model = hashOf("prop_am_roadcone_01a")},
    {.name = "Hay bale", .model = hashOf("prop_am_haybale_01a")},
    {.name = "Giant tyre", .model = hashOf("prop_am_excon_oversizedtire_01a")},
    {.name = "Explosive barrel", .model = hashOf("prop_am_barrel_exp_01a")},
    {.name = "Dumpster", .model = hashOf("prop_am_dumpster_01a")},
    {.name = "Street light", .model = hashOf("prop_am_streetlight_01a")},
    {.name = "Flamingo", .model = hashOf("prop_am_inflatable_flamingo_01a")},
};
constexpr const char *pieceNames[] = {
    "Bike ramp",        "Bowling ramp", "Container",    "Traffic cone", "Hay bale", "Giant tyre",
    "Explosive barrel", "Dumpster",     "Street light", "Flamingo",     nullptr,
};
static_assert(count(pieceNames) == count(pieces) + 1, "one name for each piece");

/* --- Tracks ---------------------------------------------------------------------------------- */

/* Numbers for the settings: a head, then the gates, then the pieces. Lengths are in tenths of a metre. */
class Track {
  public:
    static constexpr int32_t mostGates = 24;
    static constexpr int32_t mostPieces = 24;

    constexpr List<uint32_t> numbers() { return numbers_; }

    /* The file may have been changed by hand. */
    [[nodiscard]] int32_t gates() const { return within(numbers_[gateCount], mostGates); }
    [[nodiscard]] int32_t placed() const { return within(numbers_[pieceCount], mostPieces); }
    [[nodiscard]] bool isEmpty() const { return gates() == 0 && placed() == 0; }

    [[nodiscard]] Vec3 gate(int32_t index) const { return readPlace(gateStart + (index * gateSize)); }

    bool addGate(const Vec3 &place) {
        const int32_t index = gates();
        if (index == mostGates) {
            return false;
        }
        writePlace(gateStart + (index * gateSize), place);
        setGates(index + 1);
        return true;
    }

    bool removeGate() {
        if (gates() == 0) {
            return false;
        }
        setGates(gates() - 1);
        return true;
    }

    [[nodiscard]] int32_t piece(int32_t index) const {
        return within(numbers_[pieceStart + (index * pieceSize)], count(pieces) - 1);
    }
    [[nodiscard]] Vec3 piecePlace(int32_t index) const { return readPlace(pieceStart + (index * pieceSize) + 1); }
    [[nodiscard]] float pieceHeading(int32_t index) const {
        return static_cast<float>(numbers_[pieceStart + (index * pieceSize) + 4] % 360U) * degree;
    }

    bool addPiece(int32_t kind, const Vec3 &place, float heading) {
        const int32_t index = placed();
        if (index == mostPieces) {
            return false;
        }
        const int32_t start = pieceStart + (index * pieceSize);
        numbers_[start] = static_cast<uint32_t>(kind);
        writePlace(start + 1, place);
        numbers_[start + 4] = static_cast<uint32_t>(withinTurn(heading) / degree);
        numbers_[pieceCount] = static_cast<uint32_t>(index + 1);
        return true;
    }

    bool removePiece() {
        if (placed() == 0) {
            return false;
        }
        numbers_[pieceCount] = static_cast<uint32_t>(placed() - 1);
        return true;
    }

    /* In milliseconds, or 0. It only counts for the same race: so many laps, or 0 from the first gate to the last. */
    [[nodiscard]] uint32_t best(int32_t laps) const {
        return numbers_[bestLaps] == static_cast<uint32_t>(laps) ? numbers_[bestTime] : 0;
    }
    void setBest(int32_t laps, uint32_t milliseconds) {
        numbers_[bestLaps] = static_cast<uint32_t>(laps);
        numbers_[bestTime] = milliseconds;
    }

    void clear() {
        for (uint32_t &number : numbers_) {
            number = 0;
        }
    }

  private:
    static constexpr float unit = 0.1F;
    static constexpr int32_t gateCount = 0;
    static constexpr int32_t pieceCount = 1;
    static constexpr int32_t bestLaps = 2;
    static constexpr int32_t bestTime = 3;
    static constexpr int32_t gateStart = 4;
    static constexpr int32_t gateSize = 3;
    static constexpr int32_t pieceStart = gateStart + (mostGates * gateSize);
    static constexpr int32_t pieceSize = 5; /* which one, where, and its heading in degrees */

    static int32_t within(uint32_t number, int32_t most) {
        return number > static_cast<uint32_t>(most) ? 0 : static_cast<int32_t>(number);
    }

    /* The old best time was for another track. */
    void setGates(int32_t amount) {
        numbers_[gateCount] = static_cast<uint32_t>(amount);
        setBest(0, 0);
    }

    [[nodiscard]] float readLength(int32_t index) const {
        return static_cast<float>(static_cast<int32_t>(numbers_[index])) * unit;
    }
    [[nodiscard]] Vec3 readPlace(int32_t index) const {
        return {.x = readLength(index), .y = readLength(index + 1), .z = readLength(index + 2)};
    }
    void writePlace(int32_t index, const Vec3 &place) {
        const float lengths[] = {place.x, place.y, place.z};
        for (const float length : lengths) {
            numbers_[index++] = static_cast<uint32_t>(static_cast<int32_t>(length / unit));
        }
    }

    uint32_t numbers_[pieceStart + (mostPieces * pieceSize)] = {};
};

constexpr IntRange trackRange = {.min = 1, .max = 5, .step = 1, .initial = 1};

int32_t number; /* of the track, from 1 */
Track tracks[trackRange.max];
bool isShown;

Track &track() {
    return tracks[number - 1];
}

/* --- Its pieces in the world ----------------------------------------------------------------- */

/* Puts the pieces near the player in the world, one after the other, and takes them away again. */
class Builder {
  public:
    void update(const Track &from) {
        constexpr uint32_t everyFrames = 10;
        constexpr uint32_t patience = 600;
        constexpr float near = 250.0F; /* metres; farther away the world may not be loaded */
        constexpr uint8_t mostTries = 3;
        if (frameNumber() % everyFrames != 0 || (loading_ != none && frameNumber() - asked_ < patience)) {
            return;
        }
        loading_ = none;
        const Vec3 here = Player::current().position();
        for (int32_t i = 0; i < from.placed(); i++) {
            const Vec3 place = from.piecePlace(i);
            if (standing_[i] || tries_[i] >= mostTries || place.distance(here) > near) {
                continue;
            }
            const float heading = from.pieceHeading(i);
            const PropRequest request = {.model = pieces[from.piece(i)].model,
                                         .position = place,
                                         .forward = {.x = -sin(heading), .y = cos(heading)}};
            if (requestProp(request, appeared)) {
                loading_ = i;
                asked_ = frameNumber();
                tries_[i]++;
            }
            return;
        }
    }

    /* The pieces from there on leave the world. */
    void removeFrom(int32_t first) {
        for (int32_t i = first; i < Track::mostPieces; i++) {
            if (standing_[i]) {
                standing_[i].remove();
            }
            standing_[i] = {};
            tries_[i] = 0;
        }
        if (loading_ >= first) {
            loading_ = none;
        }
    }

    static Builder &builder() {
        static Builder only;
        return only;
    }

  private:
    static constexpr int32_t none = -1;

    static void appeared(const Entity &prop) { builder().add(prop); }

    void add(const Entity &prop) {
        const int32_t index = loading_;
        loading_ = none;
        if (!prop) {
            return;
        }
        if (index == none) { /* it is not wanted any more */
            prop.remove();
            return;
        }
        natives::entityKeep.call(prop, true, 0);
        menu::natives::entityHold.call(prop, true);
        standing_[index] = prop;
        tries_[index] = 0;
    }

    Entity standing_[Track::mostPieces];
    uint8_t tries_[Track::mostPieces] = {};
    int32_t loading_ = none;
    uint32_t asked_ = 0;
};

/* --- The race -------------------------------------------------------------------------------- */

constexpr IntRange widthRange = {.min = 4, .max = 30, .step = 2, .initial = 12};
constexpr IntRange lapRange = {.min = 1, .max = 20, .step = 1, .initial = 3};
constexpr const char *kindNames[] = {"Laps", "First to last gate", nullptr};
constexpr int32_t oneWay = 1;

int32_t width; /* metres */
int32_t laps;
int32_t kind;

int32_t lapsToDrive() {
    return kind == oneWay ? 0 : laps;
}

void writeTime(TextWriter &out, uint32_t milliseconds) {
    const uint32_t hundredths = milliseconds / 10;
    const uint32_t seconds = hundredths / 100;
    out.append(seconds / 60, seconds % 60 < 10 ? ":0" : ":", seconds % 60);
    out.append(hundredths % 100 < 10 ? ".0" : ".", hundredths % 100);
}

class Race {
  public:
    [[nodiscard]] bool isOn() const { return state_ != State::Off; }
    [[nodiscard]] int32_t next() const { return next_; }

    void start() {
        if (track().gates() < 2) {
            showHelp("A race needs two gates. Add them where you want to drive.");
            return;
        }
        state_ = State::Waiting;
        laps_ = lapsToDrive();
        next_ = 0;
        lap_ = 1;
        time_ = 0.0F;
        shownFor_ = 0.0F;
        isShown = true;
        showHelp("Drive through ~b~gate 1~s~. The clock starts there.");
    }

    void stop() { state_ = State::Off; }

    /* The gate the player drove through last. */
    [[nodiscard]] int32_t last() const { return next_ > 0 ? next_ - 1 : (lap_ > 1 ? track().gates() - 1 : 0); }

    void update(float passed) {
        shownFor_ -= shownFor_ > 0.0F ? passed : 0.0F;
        if (state_ == State::Driving) {
            time_ += passed;
        }
        if (isOn() && isThrough(track().gate(next_))) {
            pass();
        }
    }

    void draw() const {
        constexpr TextBox box = {.x = 920.0F, .y = 200.0F, .width = 2000.0F, .height = 110.0F, .align = Align::Center};
        constexpr uint32_t white = 0xFFFFFF;
        constexpr uint32_t gray = 0xC8D2DC;
        constexpr uint32_t gold = 0xFFC83C;
        if (!isOn() && shownFor_ <= 0.0F) {
            return;
        }
        char clock[24];
        char rest[64];
        TextWriter clockText(clock);
        TextWriter restText(rest);
        writeTime(clockText, milliseconds());
        if (!isOn()) {
            restText.append(isBest_ ? "   NEW BEST TIME" : "   FINISHED");
        } else {
            restText.append("   GATE ", next_ + 1, "/", track().gates());
            if (laps_ > 0) {
                restText.append("   LAP ", lap_, "/", laps_);
            }
            if (const uint32_t best = track().best(laps_)) {
                restText.append("   BEST ");
                writeTime(restText, best);
            }
        }
        const TextSpan spans[] = {
            {.text = clock, .size = 70, .color = isOn() ? white : gold, .font = TextFont::Headline},
            {.text = rest, .size = 36, .color = isOn() ? gray : gold},
        };
        showOverlayText(box, spans);
    }

  private:
    enum class State : uint8_t { Off, Waiting, Driving };

    [[nodiscard]] uint32_t milliseconds() const { return static_cast<uint32_t>(time_ * 1000.0F); }

    static bool isThrough(const Vec3 &gate) {
        constexpr float high = 8.0F; /* metres above and below, for jumps */
        const Vec3 way = Player::current().position() - gate;
        return way.horizontalLength() <= static_cast<float>(width) * 0.5F && way.z < high && way.z > -high;
    }

    void pass() {
        const int32_t gates = track().gates();
        if (state_ == State::Waiting) {
            state_ = State::Driving;
            next_ = 1;
        } else if (next_ == 0 && lap_ == laps_) {
            finish();
        } else if (next_ == 0) {
            lap_++;
            next_ = 1;
        } else if (next_ == gates - 1 && laps_ == 0) {
            finish();
        } else {
            next_ = (next_ + 1) % gates;
        }
    }

    void finish() {
        constexpr float resultSeconds = 10.0F;
        constexpr int32_t rockets = 10;
        const uint32_t best = track().best(laps_);
        state_ = State::Off;
        shownFor_ = resultSeconds;
        isBest_ = best == 0 || milliseconds() < best;
        if (isBest_) {
            track().setBest(laps_, milliseconds());
            if (areKnown(needs<natives::explosion>)) {
                startFireworks(rockets);
            }
        }
    }

    State state_ = State::Off;
    bool isBest_ = false;
    int32_t laps_ = 0; /* 0 from the first gate to the last */
    int32_t next_ = 0;
    int32_t lap_ = 1;
    float time_ = 0.0F; /* seconds */
    float shownFor_ = 0.0F;
};

Race race;
RealTime realTime;

/* --- Gates on the screen and the map --------------------------------------------------------- */

constexpr uint32_t pink = 0xFF5FB4;
constexpr uint32_t faint = 0xB4BEC8;

/* Across the way from the gate before to the one after. */
Vec3 acrossGate(int32_t index) {
    const int32_t gates = track().gates();
    const Vec3 before = track().gate(index > 0 ? index - 1 : (kind == oneWay ? 0 : gates - 1));
    const Vec3 after = track().gate(index < gates - 1 ? index + 1 : (kind == oneWay ? index : 0));
    const Vec3 way = (after - before).horizontal().normalized();
    return way.lengthSquared() > 0.0F ? Vec3{.x = way.y, .y = -way.x} : Vec3{.x = 1.0F};
}

void drawEdge(const Vec3 &from, const Vec3 &to, uint32_t color, float line) {
    ScreenPoint first;
    ScreenPoint second;
    if (findPoint(from, first) && findPoint(to, second)) {
        drawLine(first, second, color, line);
    }
}

void drawGate(int32_t index, uint32_t color, float line, bool hasLabel) {
    constexpr Vec3 down = {.z = -1.0F}; /* from the middle of who drove there */
    constexpr Vec3 up = {.z = 5.0F};
    const Vec3 middle = track().gate(index);
    const Vec3 side = acrossGate(index) * (static_cast<float>(width) * 0.5F);
    drawEdge(middle + side + down, middle + side + up, color, line);
    drawEdge(middle - side + down, middle - side + up, color, line);
    drawEdge(middle + side + up, middle - side + up, color, line);
    ScreenBox box;
    if (hasLabel && box.include(middle + up)) {
        char text[32];
        const auto metres = static_cast<int32_t>(middle.distance(Player::current().position()));
        TextWriter(text).append(index + 1, "  (", metres, " m)");
        writeBelow(box, text, color);
    }
}

void drawGates() {
    constexpr float far = 400.0F;     /* metres */
    constexpr int32_t mostLabels = 6; /* there is only room for some lines of text */
    constexpr float thick = 10.0F;
    constexpr float thin = 5.0F;
    if (race.isOn()) {
        const int32_t next = race.next();
        const int32_t then = (next + 1) % track().gates();
        drawGate(next, pink, thick, true);
        if (kind != oneWay || then != 0) {
            drawGate(then, faint, thin, false);
        }
        return;
    }
    int32_t labels = 0;
    for (int32_t i = 0; i < track().gates(); i++) {
        const float distance = track().gate(i).distance(Player::current().position());
        if (distance <= far) {
            drawGate(i, i == 0 ? pink : faint, thin, labels++ < mostLabels);
        }
    }
}

MapMark mark;

void updateMark() {
    constexpr uint32_t everyFrames = 15;
    if (!race.isOn()) {
        mark.hide();
    } else if (frameNumber() % everyFrames == 0) {
        mark.show(track().gate(race.next()));
    }
}

void frame() {
    const float passed = realTime.passed();
    race.update(passed);
    race.draw();
    if (areKnown(needs<mapMarkNeeds>)) {
        updateMark();
    }
    if (!isShown) {
        race.stop();
        Builder::builder().removeFrom(0);
        return;
    }
    if (areKnown(needs<propNeeds, menu::natives::entityHold, natives::entityKeep, Entity::removeNeeds>)) {
        Builder::builder().update(track());
    }
    if (areKnown(needs<screenBoxNeeds>)) {
        drawGates();
    }
}

/* --- Building -------------------------------------------------------------------------------- */

constexpr IntRange aheadRange = {.min = 3, .max = 40, .step = 1, .initial = 10};
constexpr IntRange heightRange = {.min = -20, .max = 300, .step = 5, .initial = 0};
constexpr IntRange turnRange = {.min = -180, .max = 180, .step = 15, .initial = 0};

int32_t piece;
int32_t ahead;  /* metres */
int32_t height; /* tenths of a metre */
int32_t turn;   /* degrees */

bool isRacing() {
    if (race.isOn()) {
        showHelp("Stop the race first.");
    }
    return race.isOn();
}

void addGate() {
    if (isRacing()) {
        return;
    }
    isShown = true;
    if (!track().addGate(Player::current().position())) {
        showHelp("This track is full: 24 gates.");
        return;
    }
    char text[48];
    showHelp(TextWriter(text).append("Gate ~b~", track().gates(), "~s~ is here.").text());
}

void removeGate() {
    if (!isRacing() && !track().removeGate()) {
        showHelp("There is no gate.");
    }
}

void addPiece() {
    const Player player = Player::current();
    const Vec3 forward = player.forward().horizontal().normalized();
    const float heading = headingOf(forward.x, forward.y) + (static_cast<float>(turn) * degree);
    Vec3 place = alongGround(player.position(), forward * static_cast<float>(ahead));
    place.z += static_cast<float>(height) / 10.0F;
    isShown = true;
    if (!track().addPiece(piece, place, heading)) {
        showHelp("This track is full: 24 objects.");
    }
}

void removePiece() {
    if (!track().removePiece()) {
        showHelp("There is no object.");
        return;
    }
    Builder::builder().removeFrom(track().placed());
}

void clearTrack() {
    static SecondPress press;
    if (track().isEmpty()) {
        showHelp("This track is empty.");
    } else if (press.confirms("Press again to clear this track.")) {
        race.stop();
        Builder::builder().removeFrom(0);
        track().clear();
    }
}

void trackChanged() {
    race.stop();
    Builder::builder().removeFrom(0);
}

void goTo(int32_t gate) {
    if (track().gates() == 0) {
        showHelp("There is no gate.");
        return;
    }
    Player::teleport(track().gate(gate));
}

/* --- The page -------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"race_track", number, trackRange},    {"race_kind", kind, kindNames, 0},
    {"race_laps", laps, lapRange},         {"race_gate_width", width, widthRange},
    {"race_ahead", ahead, aheadRange},     {"race_track_1", tracks[0].numbers()},
    {"race_track_2", tracks[1].numbers()}, {"race_track_3", tracks[2].numbers()},
    {"race_track_4", tracks[3].numbers()}, {"race_track_5", tracks[4].numbers()},
};
static_assert(count(tracks) == 5, "one setting for each track");

constexpr const OffsetId *pieceNeeds =
    needs<propNeeds, menu::natives::entityHold, natives::entityKeep, Entity::removeNeeds, natives::surfaceHeight>;

constexpr Item items[] = {
    Number("Track", number, trackRange).onChange(trackChanged).about("Five tracks, kept in the settings of the menu"),
    Info("On it", [](TextWriter &out) { out.append(track().gates(), " gates, ", track().placed(), " objects"); }),
    Info("Best time",
         [](TextWriter &out) {
             if (const uint32_t best = track().best(lapsToDrive())) {
                 writeTime(out, best);
             } else {
                 out.append("None yet");
             }
         }),
    Toggle("Show the track", isShown).about("Its gates and objects; they go away when you switch this off"),
    Section("Race"),
    Action("Start the race", [] { race.start(); })
        .icon(icons::raceFlag)
        .needs(needs<screenBoxNeeds>)
        .about("The clock starts at gate 1; the pink gate is the next one"),
    Action("Stop the race", [] { race.stop(); }),
    Choice("Kind of race", kind, kindNames)
        .onChange([] { race.stop(); })
        .about("In circles, or from one end to the other"),
    Number("Laps", laps, lapRange).onChange([] { race.stop(); }),
    Action("Go to gate 1", [] { goTo(0); }).needs(needs<Player::teleportNeeds>).about("Your car comes along"),
    Action("Back to the last gate", [] { goTo(race.isOn() ? race.last() : track().gates() - 1); })
        .needs(needs<Player::teleportNeeds>)
        .about("For when you are upside down in the water; the clock goes on"),
    Section("Gates"),
    Action("Add a gate here", addGate).icon(icons::plus).about("Drive to a place and press this, again and again"),
    Action("Remove the last gate", removeGate),
    Number("Gate width", width, widthRange, " m"),
    Section("Ramps and objects"),
    Choice("Object", piece, pieceNames).needs(pieceNeeds),
    Number("Metres ahead", ahead, aheadRange, " m"),
    Number("Height", height, heightRange, " dm").about("Above the ground, in tenths of a metre, to put one on another"),
    Number("Turn", turn, turnRange, " deg").about("0 is the way you look"),
    Action("Place it", addPiece).icon(icons::plus).needs(pieceNeeds).about("It stays in place when you hit it"),
    Action("Remove the last object", removePiece).needs(pieceNeeds),
    Section("Start over"),
    Action("Clear this track", clearTrack).icon(icons::cross),
};

} // namespace

const Feature raceFeature = {.settings = settings, .frame = frame};

const Page racePage = {.title = "Race & Stunt Maker", .items = items};
