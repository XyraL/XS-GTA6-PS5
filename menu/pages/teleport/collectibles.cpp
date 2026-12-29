#include "teleport/collectibles.hpp"

#include "common/fixed_list.hpp"
#include "common/map_mark.hpp"
#include "common/second_press.hpp"
#include "originals/originals.hpp"

using namespace ol;

namespace {

constexpr int32_t kindCount = 12;
constexpr const char *kindNames[] = {
    "Everything",
    "Collectible cards",
    "Gold doubloons",
    "Basketball hoops",
    "Kenton's treasures",
    "Underwater discoveries",
    "Curiosities",
    "Landmarks",
    "Street art",
    "Books and magazines",
    "Sculptures and statues",
    "Watches and clothes",
    "Flamingos and meteorites",
    nullptr,
};
static_assert(count(kindNames) == kindCount + 2, "Everything, and one name for each kind");

/* --- Which records there are ------------------------------------------------------------------ */

/* Goes through the records of one kind or of all, one after the other. */
class Records {
  public:
    void start(int32_t choice) {
        kind_ = choice == 0 ? 0 : choice - 1;
        lastKind_ = choice == 0 ? collectibleKinds.size() - 1 : kind_;
        place_ = 0;
    }

    /* Returns 0 after the last one. */
    uint32_t next() {
        while (kind_ <= lastKind_ && kind_ < collectibleKinds.size()) {
            const CollectibleKind &kind = collectibleKinds[kind_];
            const int32_t place = place_++;
            if (place < kind.spots.size()) {
                return kind.spots[place].record;
            }
            if (place - kind.spots.size() < kind.others.size()) {
                return kind.others[place - kind.spots.size()];
            }
            kind_++;
            place_ = 0;
        }
        return 0;
    }

  private:
    int32_t kind_ = 0;
    int32_t lastKind_ = -1;
    int32_t place_ = 0;
};

/* --- Marking them as found -------------------------------------------------------------------- */

int32_t markKind;
SecondPress second;

/* A few in each frame, as the game saves something for each of them. */
class Marker {
  public:
    void start(int32_t choice) {
        records_.start(choice);
        isOn_ = true;
        done_ = refused_ = 0;
        showHelp("Marking them as found. This takes some seconds.");
    }

    void stop() { isOn_ = false; }
    [[nodiscard]] bool isOn() const { return isOn_; }

    void update() {
        constexpr int32_t looksEach = 40;
        constexpr int32_t marksEach = 3;
        int32_t marked = 0;
        for (int32_t i = 0; isOn_ && i < looksEach && marked < marksEach; i++) {
            const uint32_t record = records_.next();
            if (record == 0) {
                finish();
                return;
            }
            const finds::Mark result = finds::mark(record);
            marked += result == finds::Mark::Already ? 0 : 1;
            done_ += result == finds::Mark::Done ? 1 : 0;
            refused_ += result == finds::Mark::Refused ? 1 : 0;
        }
    }

  private:
    void finish() {
        char text[128];
        TextWriter out(text);
        isOn_ = false;
        if (done_ == 0 && refused_ == 0) {
            out.append("There was nothing left to mark.");
        } else {
            out.append("Marked as found: ~b~", done_, "~s~.");
            if (refused_ > 0) {
                out.append(" Left alone: ", refused_, ".");
            }
            out.append(" Save the game to keep it.");
        }
        showHelp(text);
        log(text);
    }

    Records records_;
    bool isOn_ = false;
    int32_t done_ = 0;
    int32_t refused_ = 0;
};

Marker marker;

void markAll() {
    if (marker.isOn()) {
        marker.stop();
        showHelp("Stopped.");
    } else if (!finds::exists(collectibleKinds[0].spots[0].record)) {
        showHelp("The game has no list of finds now. Try again when your save is loaded.");
    } else if (second.confirms("This cannot be undone and may give you trophies. Press again to do it.", markKind)) {
        marker.start(markKind);
    }
}

/* --- How many are found ----------------------------------------------------------------------- */

struct Found {
    int32_t found = 0;
    int32_t all = 0;
};

Found counted;

/* Only for the page, some in each frame. */
class Counter {
  public:
    void restart() {
        records_.start(markKind);
        now_ = {};
    }

    void update() {
        constexpr int32_t looksEach = 60;
        for (int32_t i = 0; i < looksEach; i++) {
            const uint32_t record = records_.next();
            if (record == 0) {
                counted = now_;
                restart();
                return;
            }
            if (finds::exists(record)) {
                now_.all++;
                now_.found += finds::isFound(record) ? 1 : 0;
            }
        }
    }

  private:
    Records records_;
    Found now_;
};

Counter counter;

void kindChanged() {
    counted = {};
    counter.restart();
}

/* --- The way to the nearest missing one -------------------------------------------------------- */

bool finderOn;
int32_t finderKind;

constexpr float unknownHeight = -9000.0F;

struct Target {
    const CollectibleSpot *spot = nullptr;
    int32_t kind = 0;

    [[nodiscard]] Vec3 position() const { return {.x = spot->x, .y = spot->y, .z = spot->z}; }
    [[nodiscard]] bool hasHeight() const { return spot->z > unknownHeight; }
};

class Finder {
  public:
    void update() {
        if (!finderOn) {
            mark_.hide();
            target_ = {};
            return;
        }
        constexpr uint32_t searchFrames = 45;
        if (frameNumber() % searchFrames == 0 || target_.spot == nullptr) {
            look();
        }
        if (target_.spot != nullptr) {
            mark_.show(target_.position());
            tell();
        } else {
            mark_.hide();
        }
    }

    void look() { target_ = nearest(); }

    /* Leaves the one it shows for later, until the menu starts again. */
    void skip() {
        if (target_.spot == nullptr) {
            showHelp("Switch the finder on first.");
            return;
        }
        if (skipped_.isFull()) {
            skipped_.remove(0);
        }
        skipped_.add(target_.spot->record);
        look();
    }

    void goThere() {
        constexpr Vec3 middle = {.z = 1.0F}; /* of the player, above the ground */
        const Target target = nearest();
        if (target.spot == nullptr) {
            showHelp("You have found all of these.");
        } else if (target.hasHeight()) {
            Player::teleport(target.position() + middle);
        } else {
            Player::teleport(target.position(), Arrival::Ground);
        }
    }

    void forget() {
        target_ = {};
        skipped_.clear();
    }

  private:
    [[nodiscard]] Target nearest() const {
        const Vec3 center = Player::current().position().horizontal();
        Target best;
        float bestDistance = 0.0F;
        for (int32_t kind = 0; kind < collectibleKinds.size(); kind++) {
            if (finderKind != 0 && finderKind != kind + 1) {
                continue;
            }
            for (const CollectibleSpot &spot : collectibleKinds[kind].spots) {
                const float distance = center.distanceSquared({.x = spot.x, .y = spot.y});
                /* Looking it up costs more than the distance, so that comes last. */
                if ((best.spot == nullptr || distance < bestDistance) && !skipped_.has(spot.record) &&
                    finds::exists(spot.record) && !finds::isFound(spot.record)) {
                    best = {.spot = &spot, .kind = kind};
                    bestDistance = distance;
                }
            }
        }
        return best;
    }

    void tell() const {
        constexpr float kilometre = 1000.0F;
        const Vec3 way = target_.position() - Player::current().position();
        const float distance = way.horizontalLength();
        char big[24];
        char rest[96];
        TextWriter bigText(big);
        TextWriter out(rest);
        if (distance < kilometre) {
            bigText.append(static_cast<int32_t>(distance), " m");
        } else {
            const auto tenths = static_cast<int32_t>(distance / (kilometre / 10.0F));
            bigText.append(tenths / 10, ".", tenths % 10, " km");
        }
        out.append("   ", sideOf(way), "   ", kindNames[target_.kind + 1]);
        constexpr float level = 4.0F; /* metres */
        if (target_.hasHeight() && distance < kilometre && (way.z > level || way.z < -level)) {
            out.append(way.z > 0.0F ? ", " : ", ", static_cast<int32_t>(way.z > 0.0F ? way.z : -way.z),
                       way.z > 0.0F ? " m up" : " m down");
        }
        originals::showLine(big, originals::gold, rest);
    }

    /* As seen from where the player looks. */
    static const char *sideOf(const Vec3 &way) {
        constexpr const char *sides[] = {"AHEAD", "AHEAD LEFT",   "LEFT",  "BEHIND LEFT",
                                         "BEHIND", "BEHIND RIGHT", "RIGHT", "AHEAD RIGHT"};
        constexpr float part = fullTurn / static_cast<float>(count(sides));
        const Vec3 look = cameraForward();
        const float turn = withinTurn(headingOf(way.x, way.y) - headingOf(look.x, look.y) + (part * 0.5F));
        return sides[clamp(static_cast<int32_t>(turn / part), 0, count(sides) - 1)];
    }

    Target target_;
    MapMark mark_;
    FixedList<uint32_t, 32> skipped_;
};

Finder finder;

/* --- The page --------------------------------------------------------------------------------- */

void frame() {
    marker.update();
    finder.update();
    if (isMenuOpen()) {
        counter.update();
    }
}

constexpr Setting settings[] = {
    {"collectible_finder", finderOn, false},
    {"collectible_finder_kind", finderKind, kindNames, 0},
};

constexpr const OffsetId *finderNeeds = needs<findNeeds, mapMarkNeeds, natives::entityPosition>;

constexpr Item items[] = {
    Section("Finder"),
    Toggle("Show the nearest missing one", finderOn)
        .icon(icons::pin)
        .onChange([] { finder.look(); })
        .needs(finderNeeds)
        .about("Marks it on your map and tells you how far it is and which way"),
    Choice("Look for", finderKind, kindNames).withoutPosition().onChange([] { finder.look(); }).needs(finderNeeds),
    Action("Not this one, show the next", [] { finder.skip(); })
        .needs(finderNeeds)
        .about("Leaves it out until you start the menu again"),
    Action("Teleport to the nearest missing one", [] { finder.goThere(); })
        .needs(needs<findNeeds, Player::teleportNeeds>)
        .about("Of the kind above; you still pick it up yourself"),
    Section("Mark as found"),
    Choice("Which ones", markKind, kindNames).withoutPosition().onChange(kindChanged).needs(needs<findNeeds>),
    Info("Found",
         [](TextWriter &out) {
             if (counted.all == 0) {
                 out.append("...");
             } else {
                 out.append(counted.found, " of ", counted.all);
             }
         })
        .icon(icons::trophy)
        .needs(needs<findNeeds>),
    Action("Mark all of these as found", markAll)
        .icon(icons::check)
        .needs(needs<findMarkNeeds>)
        .about("Stays in your save for good, so save in another slot first; gives nothing to sell"),
};

} // namespace

const Feature collectiblesFeature = {
    .settings = settings,
    .init =
        [] {
            marker.stop();
            finder.forget();
            kindChanged();
        },
    .frame = frame,
};

const Page collectiblesPage = {.title = "Collectibles", .items = items};
