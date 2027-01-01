#include "online/server_settings.hpp"

#include "online/rules.hpp"

using namespace ol;

namespace lan {

bool isPvp;

namespace {

int32_t kept[XL_RULES]; /* for the games of this player */

/* What the page shows. */
int32_t shown[XL_RULES];
bool switched[XL_RULES];
bool isPvpShown;
uint32_t changedAt; /* the host needs a moment to tell about it */

bool isJoined() {
    return online::status().state == online::State::Joined;
}

constexpr IntRange rangeOf(int32_t least, int32_t most, int32_t normal) {
    return {.min = least, .max = most, .step = 1, .initial = normal};
}

/* As the library has them. A test compares them. */
constexpr IntRange ranges[XL_RULES] = {
    rangeOf(0, 300, 100),       rangeOf(0, XL_EVERYBODY, 40),
    rangeOf(0, 1, 1),           rangeOf(0, XL_EVERYBODY, XL_EVERYBODY),
    rangeOf(0, 2, 0),           rangeOf(0, 1, 0),
    rangeOf(0, 1, 0),           rangeOf(0, 1, 0),
    rangeOf(0, 3, 0),           rangeOf(0, 2, 0),
    rangeOf(0, 1439, 720),      rangeOf(10, 1440, 120),
    rangeOf(0, XL_WEATHERS, 0), rangeOf(0, 500, 0),
    rangeOf(0, 20, 0),          rangeOf(1, 5, 1),
    rangeOf(0, 2, 0),           rangeOf(0, 1, 0),
    rangeOf(0, 1, 0),           rangeOf(25, 100, 100),
};

/* --- Choices that stand for numbers --- */

constexpr const char *reachNames[] = {"Nobody", "10 m", "20 m", "40 m", "80 m", "150 m", "Everybody", nullptr};
constexpr int32_t reaches[] = {0, 10, 20, 40, 80, 150, XL_EVERYBODY};
static_assert(count(reachNames) == count(reaches) + 1, "a name for each");

constexpr const char *runNames[] = {"As usual", "x2", "x3", "x4", "x5", nullptr};
constexpr int32_t runs[] = {1, 2, 3, 4, 5};
static_assert(count(runNames) == count(runs) + 1, "a name for each");

constexpr const char *dayNames[] = {"10 minutes", "30 minutes", "1 hour",   "2 hours (usual)",
                                    "4 hours",    "12 hours",   "24 hours", nullptr};
constexpr int32_t days[] = {10, 30, 60, 120, 240, 720, 1440};
static_assert(count(dayNames) == count(days) + 1, "a name for each");

constexpr int32_t minutesInHour = 60;

List<const int32_t> numbersOf(int32_t rule) {
    switch (rule) {
    case XL_RULE_VOICE:
    case XL_RULE_CHAT:
        return reaches;
    case XL_RULE_RUN:
        return runs;
    case XL_RULE_DAY:
        return days;
    default:
        return {};
    }
}

int32_t nearest(List<const int32_t> numbers, int32_t value) {
    const auto away = [value](int32_t number) { return number > value ? number - value : value - number; };
    int32_t best = 0;
    for (int32_t i = 1; i < numbers.size(); i++) {
        best = away(numbers[i]) < away(numbers[best]) ? i : best;
    }
    return best;
}

void show(int32_t rule, int32_t value) {
    const List<const int32_t> numbers = numbersOf(rule);
    switched[rule] = value != 0;
    shown[rule] = numbers.size() > 0 ? nearest(numbers, value) : rule == XL_RULE_CLOCK ? value / minutesInHour : value;
}

/* --- Changing --- */

/* In a file, in the game, and on the page. */
void set(xl_rule rule, int32_t value) {
    if (!isJoined() || online::status().isHost) {
        kept[rule] = value;
    }
    if (isJoined()) {
        online::setRule(rule, static_cast<uint16_t>(value));
        changedAt = tickNumber();
    }
    show(rule, value);
}

/* Returns false, with a note on the screen, for somebody who only plays here. */
bool mayChange() {
    if (!isJoined() || isAdmin()) {
        return true;
    }
    changedAt = 0;
    showHelp("Only the host and the admins can change this.");
    return false;
}

/* When the host takes over the time, it goes on from the one that it is. */
void takeTime(int32_t way) {
    const TimeOfDay now = World::time();
    set(XL_RULE_CLOCK, (now.hour * minutesInHour) + now.minute);
    set(XL_RULE_TIME, way);
}

template <xl_rule rule> void change() {
    constexpr int32_t runsOn = 1;
    if (!mayChange()) {
        return;
    }
    const int32_t before = isJoined() ? int32_t{ruleNow(XL_RULE_TIME)} : kept[XL_RULE_TIME];
    const List<const int32_t> numbers = numbersOf(rule);
    const int32_t value = numbers.size() > 0 ? numbers[shown[rule]] : shown[rule];
    if constexpr (rule == XL_RULE_TIME) {
        if (before == 0 && value != 0) {
            takeTime(value);
            return;
        }
    }
    if constexpr (rule == XL_RULE_DAY || rule == XL_RULE_WEATHER || rule == XL_RULE_CLOCK) {
        if (before == 0) { /* or else it would do nothing */
            takeTime(runsOn);
        }
    }
    set(rule, rule == XL_RULE_CLOCK ? value * minutesInHour : value);
}

template <xl_rule rule> void flip() {
    if (mayChange()) {
        set(rule, switched[rule] ? 1 : 0);
    }
}

void changePvp() {
    if (!mayChange()) {
        return;
    }
    if (!isJoined() || online::status().isHost) {
        isPvp = isPvpShown;
    }
    if (isJoined()) {
        online::command(XL_COMMAND_PVP, -1, isPvpShown ? 1 : 0);
        changedAt = tickNumber();
    }
}

void resetAll() {
    if (!mayChange()) {
        return;
    }
    for (int32_t i = 0; i < XL_RULES; i++) {
        set(static_cast<xl_rule>(i), ranges[i].initial);
    }
    showHelp("All of it is as usual again.");
}

/* --- The page --- */

constexpr const char *nameNames[] = {"Up to them", "Only near", "None", nullptr};
constexpr const char *streetNames[] = {"Up to them", "None", "A few", "As usual", nullptr};
constexpr const char *timeNames[] = {"First player's", "Runs", "Stands still", nullptr};
constexpr const char *carNames[] = {"As usual", "Fast", "Crazy", nullptr};
constexpr const char *weatherNames[] = {"Changes",      "Sunny",     "Clear",     "Clouds",  "Overcast", "Dark clouds",
                                        "Misty",        "Fog",       "Drizzle",   "Showers", "Rain",     "Thunder",
                                        "Thunderstorm", "Hurricane", "Sandstorm", nullptr};
static_assert(count(weatherNames) == XL_WEATHERS + 2, "one for each, and for changing");

constexpr IntRange damageRange = {.min = 0, .max = 300, .step = 25, .initial = 100};
constexpr IntRange limitRange = {.min = 0, .max = 500, .step = 10, .initial = 0};
constexpr IntRange jumpRange = {.min = 0, .max = 20, .step = 1, .initial = 0};
constexpr IntRange speedRange = {.min = 25, .max = 100, .step = 5, .initial = 100};
constexpr IntRange hourRange = {.min = 0, .max = 23, .step = 1, .initial = 12};

constexpr Item items[] = {
    Info("You can",
         [](TextWriter &out) {
             out.append(!isJoined() ? "set up your own game" : isAdmin() ? "change all of it" : "only look");
         }),
    Section("Roleplay"),
    Choice("Voices reach", shown[XL_RULE_VOICE], reachNames)
        .withoutPosition()
        .onChange(change<XL_RULE_VOICE>)
        .about("Voice chat. Voices get quieter on the way there"),
    Toggle("Radio channels", switched[XL_RULE_RADIO])
        .onChange(flip<XL_RULE_RADIO>)
        .about("Those on the same channel hear each other everywhere"),
    Choice("Messages reach", shown[XL_RULE_CHAT], reachNames)
        .withoutPosition()
        .onChange(change<XL_RULE_CHAT>)
        .about("With /ooc in front, a message goes to everybody. /me and /do are for what you act"),
    Choice("Names above heads", shown[XL_RULE_NAMES], nameNames).withoutPosition().onChange(change<XL_RULE_NAMES>),
    Toggle("No players on the map", switched[XL_RULE_MARKS]).onChange(flip<XL_RULE_MARKS>),
    Toggle("No guns", switched[XL_RULE_GUNS]).onChange(flip<XL_RULE_GUNS>).about("Guns go back into the pocket"),
    Toggle("Players can hurt each other", isPvpShown).onChange(changePvp),
    Number("Damage between players", shown[XL_RULE_DAMAGE], damageRange, "%").onChange(change<XL_RULE_DAMAGE>),
    Section("World"),
    Choice("Time", shown[XL_RULE_TIME], timeNames)
        .withoutPosition()
        .onChange(change<XL_RULE_TIME>)
        .about("Runs: the same clock and weather for everybody, also while nobody is there"),
    Number("Clock", shown[XL_RULE_CLOCK], hourRange, ":00").onChange(change<XL_RULE_CLOCK>).about("Sets the time now"),
    Choice("A day lasts", shown[XL_RULE_DAY], dayNames).withoutPosition().onChange(change<XL_RULE_DAY>),
    Choice("Weather", shown[XL_RULE_WEATHER], weatherNames).withoutPosition().onChange(change<XL_RULE_WEATHER>),
    Choice("Traffic and people", shown[XL_RULE_STREETS], streetNames)
        .withoutPosition()
        .onChange(change<XL_RULE_STREETS>),
    Toggle("No police", switched[XL_RULE_POLICE]).onChange(flip<XL_RULE_POLICE>).about("Nobody gets stars"),
    Number("Speed limit, km/h (0 = none)", shown[XL_RULE_LIMIT], limitRange).onChange(change<XL_RULE_LIMIT>),
    Section("Fun"),
    Number("Everybody jumps (0 = usual)", shown[XL_RULE_JUMP], jumpRange, " m").onChange(change<XL_RULE_JUMP>),
    Choice("Everybody runs", shown[XL_RULE_RUN], runNames).withoutPosition().onChange(change<XL_RULE_RUN>),
    Choice("Cars", shown[XL_RULE_CARS], carNames)
        .withoutPosition()
        .onChange(change<XL_RULE_CARS>)
        .about("Faster than the engine alone, while R2 is held"),
    Toggle("Endless ammo", switched[XL_RULE_AMMO]).onChange(flip<XL_RULE_AMMO>),
    Toggle("Nobody can die", switched[XL_RULE_DEATH]).onChange(flip<XL_RULE_DEATH>),
    Number("Speed of the game", shown[XL_RULE_SPEED], speedRange, "%")
        .onChange(change<XL_RULE_SPEED>)
        .about("Slow motion for everybody"),
    Section("All"),
    Action("Everything as usual", resetAll).icon(icons::cross),
};

constexpr Setting settings[] = {
    {"online_pvp", isPvp, true},
    {"rule_damage", kept[XL_RULE_DAMAGE], ranges[XL_RULE_DAMAGE]},
    {"rule_voice", kept[XL_RULE_VOICE], ranges[XL_RULE_VOICE]},
    {"rule_radio", kept[XL_RULE_RADIO], ranges[XL_RULE_RADIO]},
    {"rule_chat", kept[XL_RULE_CHAT], ranges[XL_RULE_CHAT]},
    {"rule_names", kept[XL_RULE_NAMES], ranges[XL_RULE_NAMES]},
    {"rule_marks", kept[XL_RULE_MARKS], ranges[XL_RULE_MARKS]},
    {"rule_police", kept[XL_RULE_POLICE], ranges[XL_RULE_POLICE]},
    {"rule_guns", kept[XL_RULE_GUNS], ranges[XL_RULE_GUNS]},
    {"rule_streets", kept[XL_RULE_STREETS], ranges[XL_RULE_STREETS]},
    {"rule_time", kept[XL_RULE_TIME], ranges[XL_RULE_TIME]},
    {"rule_clock", kept[XL_RULE_CLOCK], ranges[XL_RULE_CLOCK]},
    {"rule_day", kept[XL_RULE_DAY], ranges[XL_RULE_DAY]},
    {"rule_weather", kept[XL_RULE_WEATHER], ranges[XL_RULE_WEATHER]},
    {"rule_limit", kept[XL_RULE_LIMIT], ranges[XL_RULE_LIMIT]},
    {"rule_jump", kept[XL_RULE_JUMP], ranges[XL_RULE_JUMP]},
    {"rule_run", kept[XL_RULE_RUN], ranges[XL_RULE_RUN]},
    {"rule_cars", kept[XL_RULE_CARS], ranges[XL_RULE_CARS]},
    {"rule_ammo", kept[XL_RULE_AMMO], ranges[XL_RULE_AMMO]},
    {"rule_death", kept[XL_RULE_DEATH], ranges[XL_RULE_DEATH]},
    {"rule_speed", kept[XL_RULE_SPEED], ranges[XL_RULE_SPEED]},
};
static_assert(count(settings) == XL_RULES + 1, "one for each rule, and for players who hurt each other");

} // namespace

void sendServerSettings() {
    for (int32_t i = 0; i < XL_RULES; i++) {
        if (kept[i] != ranges[i].initial) {
            online::setRule(static_cast<xl_rule>(i), static_cast<uint16_t>(kept[i]));
        }
    }
    changedAt = tickNumber();
}

void updateServerSettings() {
    constexpr uint32_t patience = 45; /* frames */
    if (changedAt != 0 && tickNumber() - changedAt < patience) {
        return;
    }
    const online::Status &status = online::status();
    for (int32_t i = 0; i < XL_RULES; i++) {
        show(i, isJoined() ? int32_t{status.rules[i]} : kept[i]);
    }
    isPvpShown = isJoined() ? status.isPvp : isPvp;
}

const Page serverSettingsPage = {.title = "Server settings", .items = items, .hasFixedRows = true};

} // namespace lan

const Feature serverSettingsFeature = {.settings = lan::settings};
