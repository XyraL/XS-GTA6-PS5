#include "check.hpp"
#include "core/money_abi.hpp"
#include "fake_marks.hpp"
#include "fake_street.hpp"
#include "game.hpp"

#include "common/roads.hpp"
#include "scripts/script.hpp"
#include "scripts/scripts.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace ol;

namespace {

using Street = FakeStreet;
using Files = std::vector<std::pair<std::string, std::string>>;

ScriptBox &box() {
    return test::game.host.shared->scripts;
}

/* What the loader does when it was asked to read the folder. */
void answer(const Files &files) {
    uint32_t used = 0;
    box().count = 0;
    for (const auto &[name, text] : files) {
        ScriptBox::File &file = box().files[box().count++];
        file = {};
        std::memcpy(file.name, name.c_str(), std::min(name.size() + 1, sizeof file.name));
        file.start = used;
        file.size = static_cast<uint32_t>(text.size());
        std::memcpy(box().text + used, text.data(), text.size());
        used += file.size;
    }
    box().list = box().wanted;
}

/* Something in the folder is different. */
void change(const Files &files) {
    box().changes++;
    test::frame();
    answer(files);
    test::frames(2);
}

void begin(const Files &files, const std::string &settings = "") {
    test::start(settings.c_str());
    test::frame();
    answer(files);
    test::frames(2);
}

scripts::Script &script(const char *name) {
    for (scripts::Script &one : scripts::all) {
        if (one.isThere && std::strcmp(one.name, name) == 0) {
            return one;
        }
    }
    check::fail(__FILE__, __LINE__, std::string("there is no script ") + name);
    return scripts::all[0];
}

/* A script of its own, which runs from now on. */
void run(const std::string &text) {
    begin({{"test", text}});
    scripts::setOn(script("test"), true);
    test::frames(3);
}

/* The same on a street with people and cars. */
void runOnStreet(const std::string &text) {
    begin({{"test", text}});
    Street::use();
    Street::addCar(); /* in slot 0, as the menu cannot find a new one there */
    test::putRest(needs<vehicleNeeds, personNeeds, Entity::removeNeeds, nearbyNeeds, Vehicle::seatNeeds,
                        Vehicle::engineNeeds, Person::followNeeds, natives::entityVelocity, natives::entityFreeze>);
    scripts::setOn(script("test"), true);
    test::frames(3);
}

void seconds(int32_t time) {
    for (int32_t i = 0; i < time * 5; i++) {
        test::game.clock += 200'000;
        test::frame();
    }
}

bool isGone(int32_t slot) {
    return Street::isGone(Entity(Street::Entities::handle(slot)));
}

bool saysHelp(const char *text) {
    return test::game.help.find(text) != std::string::npos;
}

bool hasProblem(const char *text) {
    return std::strstr(script("test").problem, text) != nullptr;
}

/* The last text that the script showed, or its problem. */
void checkHelp(int line, const char *text) {
    if (!saysHelp(text)) {
        check::fail(__FILE__, line, "\"" + test::game.help + "\" expected \"" + text + "\"");
    }
}

} // namespace

#define SAYS(text) checkHelp(__LINE__, text)

/* --- The page --------------------------------------------------------------------------------------- */

TEST(scriptsShowUpAndAreOffAtFirst) {
    begin({{"alpha", "notify('hello from ' .. script.name())"}, {"beta", "notify('no')"}});
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Scripts"));
    CHECK(test::shows("alpha"));
    CHECK(test::shows("beta"));
    CHECK(!test::shows("(on)"));
    CHECK(!saysHelp("hello"));
    CHECK(test::choose("alpha"));
    CHECK(test::choose("Run this script"));
    test::frames(3);
    SAYS("hello from alpha");
    CHECK(scripts::isRunning(script("alpha")));
    CHECK(!scripts::isRunning(script("beta")));
    CHECK(test::choose("Run this script"));
    CHECK(!scripts::isRunning(script("alpha")));
}

TEST(theEmptyFolderIsExplained) {
    begin({});
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Scripts"));
    CHECK(test::shows("No scripts yet"));
    CHECK(test::shows("scripts"));
}

TEST(aScriptHasItsOwnRows) {
    begin({{"test", R"(
        menu.title('My script')
        menu.section('Things')
        menu.button('Press me', function() notify('pressed') end, 'It says so')
        local sure = menu.toggle('Sure', true, function(on) notify('sure ' .. tostring(on)) end)
        menu.number('Amount', {min = 0, max = 10, step = 2, value = 4, unit = 'm'}, function(n) notify('n' .. n) end)
        menu.number('Part', {min = 0, max = 1, step = 0.25}, function(n) notify('p' .. n) end)
        menu.choice('Which', {'one', 'two', 'three'}, function(i, name) notify(i .. name) end)
        local text = menu.info('Score', 12)
        menu.button('Change', function()
            text:set('new text')
            sure:set(false)
            notify(tostring(sure:get()) .. text:get())
        end)
        menu.button('Less', function() text:remove() notify(tostring(pcall(text.get, text))) end)
    )"}});
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Scripts"));
    CHECK(test::choose("test"));
    CHECK(test::choose("Run this script"));
    test::frames(3);
    CHECK(test::shows("My script"));
    CHECK(test::shows("Things"));
    CHECK(test::choose("Press me"));
    test::frames(2);
    SAYS("pressed");
    CHECK(test::choose("Sure"));
    test::frames(2);
    SAYS("sure false");
    CHECK(test::select("Amount"));
    test::press(buttons::padRight);
    test::frames(2);
    SAYS("n6");
    CHECK(test::select("Part"));
    test::press(buttons::padRight);
    test::frames(2);
    SAYS("p0.25");
    CHECK(test::select("Which"));
    test::press(buttons::padRight);
    test::frames(2);
    SAYS("2two");
    CHECK(test::shows("12"));
    CHECK(test::choose("Change"));
    test::frames(2);
    SAYS("falsenew text");
    CHECK(test::shows("new text"));
    CHECK(test::choose("Less"));
    test::frames(3);
    SAYS("false");
    CHECK(!test::shows("Score"));
    test::press(buttons::circle);
    CHECK(test::shows("My script (on)"));
}

/* Rows that come and go must not mix up those of others. */
TEST(rowsKeepTheirPlaceWhenThereIsNoRoom) {
    const std::string many = R"(
        local rows = {}
        for i = 1, 40 do rows[i] = menu.choice('row ' .. i, {'a' .. i, 'b' .. i}) end
        for i = 1, 39 do rows[i]:remove() end
        CreateThread(function()
            while true do
                Wait(0)
                local more = {}
                for i = 1, 30 do more[i] = menu.choice('new ' .. i, {'c' .. i, 'd' .. i}) end
                local _, name = rows[40]:get()
                assert(name == 'a40')
                for i = 1, 30 do
                    local _, one = more[i]:get()
                    assert(one == 'c' .. i)
                    more[i]:remove()
                end
            end
        end)
    )";
    begin({{"a", many}, {"b", many}, {"c", many}, {"test", "for i = 1, 41 do menu.section('x') end"}});
    for (const char *const name : {"a", "b", "c", "test"}) {
        scripts::setOn(script(name), true);
    }
    test::frames(30);
    for (const char *const name : {"a", "b", "c"}) {
        CHECK_EQUAL(std::string(script(name).problem), "");
    }
    CHECK(hasProblem("a script can have 40 rows"));
}

/* --- Running ---------------------------------------------------------------------------------------- */

TEST(threadsWaitAndGoOn) {
    run(R"(
        CreateThread(function()
            local n = 0
            while true do
                Wait(1000)
                n = n + 1
                notify('second ' .. n)
            end
        end)
        SetTimeout(5500, function() notify('late') script.stop() end)
    )");
    CHECK(!saysHelp("second"));
    seconds(3);
    CHECK(saysHelp("second 2") || saysHelp("second 3"));
    seconds(4);
    SAYS("late");
    CHECK(!scripts::isRunning(script("test")));
    CHECK(!script("test").isOn);
}

TEST(theScriptItselfMayWait) {
    run("notify('first') Wait(2000) notify('then')");
    SAYS("first");
    seconds(3);
    SAYS("then");
    CHECK_EQUAL(std::string(script("test").problem), "");
}

TEST(aLoopWithoutAnEndIsStopped) {
    run("CreateThread(function() notify('fine') end) while true do end");
    CHECK(hasProblem("test:1:"));
    CHECK(script("test").problem[0] != '\0');
    seconds(1);
    CHECK(scripts::isRunning(script("test")));
}

TEST(problemsAreShown) {
    run("local x = \n");
    CHECK(hasProblem("test:"));
    CHECK(!scripts::isRunning(script("test")));
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Scripts"));
    CHECK(test::shows("test (problem)"));

    run("\n\nnothing.here = 1");
    CHECK(hasProblem("test:3:"));
    run("CreateThread(function() while true do Wait(0) SetTimeout(0, function() error('no') end) end end)");
    test::frames(60);
    CHECK(hasProblem("too many problems"));
    CHECK(!scripts::isRunning(script("test")));
}

TEST(scriptsCannotReachTheConsole) {
    run(R"(
        for _, name in ipairs{'io', 'os', 'package', 'debug', 'require', 'dofile', 'loadfile'} do
            assert(_G[name] == nil, name)
        end
        assert(string.dump == nil or not load(string.dump(function() end)), 'dump')
        assert(not load('\27Lua') and load('return 1')() == 1)
        notify('safe')
    )");
    CHECK_EQUAL(std::string(script("test").problem), "");
    SAYS("safe");
}

TEST(eventsReachTheirHandlers) {
    run(R"(
        on('menuOpened', function() notify('opened') end)
        AddEventHandler('menuClosed', function() Wait(100) notify('closed') end)
        on('my:thing', function(a, b) notify(a + b) end)
        SetTimeout(5000, function() TriggerEvent('my:thing', 40, 2) end)
        assert(not pcall(on, 'menuOpend', print))
        assert(not pcall(emit, 'thing'))
    )");
    CHECK_EQUAL(std::string(script("test").problem), "");
    test::openMenu();
    test::frames(2);
    SAYS("opened");
    test::press(test::openCombo);
    seconds(1);
    SAYS("closed");
    seconds(5);
    SAYS("42");
}

TEST(vectorsCount) {
    run(R"(
        local a = vector3(3, 4, 0)
        assert(#a == 5 and a:length() == 5)
        assert(a + vector3(1, 1, 1) == vector3(4, 5, 1))
        assert(a * 2 == 2 * a and (a * 2).x == 6)
        assert((a - a) == vector3(0, 0, 0) and -a == vector3(-3, -4, 0))
        assert(a / 2 == vec3(1.5, 2, 0))
        assert(a:distance(vector3(3, 4, 2)) == 2 and a:dot(vector3(1, 0, 0)) == 3)
        assert(math.abs(#a:normal() - 1) < 0.001)
        assert(not pcall(vector3, 1, 2))
        assert(not pcall(function() return a + 1 end))
        notify(tostring(vector3(1, 2, 3)))
    )");
    CHECK_EQUAL(std::string(script("test").problem), "");
    SAYS("vector3(1.0, 2.0, 3.0)");
}

/* --- Files ------------------------------------------------------------------------------------------ */

TEST(aChangedFileStartsAgain) {
    begin({{"test", "notify('old') on('stopped', function() notify('bye') end)"}});
    scripts::setOn(script("test"), true);
    test::frames(3);
    SAYS("old");
    change({{"test", "notify('new')"}, {"zeta", "notify('zeta')"}});
    test::frames(3);
    CHECK(scripts::isRunning(script("test")));
    CHECK(!scripts::isRunning(script("zeta")));
    change({{"zeta", "notify('zeta')"}});
    CHECK_EQUAL(scripts::all[0].isThere, false);
    CHECK_EQUAL(ScriptFiles::count(), 1);
}

TEST(aNewFileIsAnnounced) {
    begin({});
    change({{"bank job", "notify('go')"}});
    SAYS("New script: ~b~bank job");
}

TEST(aFileWithAProblemDoesNotRun) {
    begin({});
    box().changes++;
    test::frame();
    answer({{"test", ""}});
    box().files[0].problem = ScriptBox::Problem::TooLarge;
    test::frames(2);
    scripts::setOn(script("test"), true);
    test::frames(2);
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Scripts"));
    CHECK(test::shows("test"));
}

TEST(valuesAreKept) {
    run(R"(
        assert(storage.get('none') == nil and storage.get('none', 5) == 5)
        storage.set('text', 'a;b %~ c\n')
        storage.set('number', 12.5)
        storage.set('whole', 7)
        storage.set('yes', true)
        storage.set('gone', 1)
        storage.set('gone', nil)
        storage.set('whole', 8)
        assert(not pcall(storage.set, 'table', {}))
        assert(not pcall(storage.set, 'long', ('x'):rep(401)))
    )");
    CHECK_EQUAL(std::string(script("test").problem), "");
    const std::string check = R"(
        assert(storage.get('text') == 'a;b %~ c\n')
        assert(storage.get('number') == 12.5)
        assert(math.type(storage.get('whole')) == 'integer' and storage.get('whole') == 8)
        assert(storage.get('yes') == true and storage.get('gone', 'no') == 'no')
        notify('all there')
    )";
    test::openMenu();
    test::press(test::openCombo);
    CHECK(test::game.saved.find("scripts_kept=") != std::string::npos);
    const std::string settings = test::game.saved;
    begin({{"other", "assert(storage.get('yes') == nil) notify('own')"}, {"test", check}}, settings);
    scripts::setOn(script("test"), true);
    test::frames(3);
    CHECK_EQUAL(std::string(script("test").problem), "");
    SAYS("all there");
    scripts::setOn(script("other"), true);
    test::frames(3);
    SAYS("own");
}

TEST(tooManyKeptValuesAreAnError) {
    run("for i = 1, 100 do storage.set('k' .. i, ('x'):rep(200)) end");
    CHECK(hasProblem("no more room"));
}

/* --- The start of the game -------------------------------------------------------------------------- */

TEST(scriptsStartWithTheGame) {
    begin({{"test", "notify('up')"}, {"test 2", "notify('not me')"}}, "scripts_on=test/\n");
    seconds(5);
    CHECK(!scripts::isRunning(script("test")));
    seconds(12);
    CHECK(scripts::isRunning(script("test")));
    CHECK(!scripts::isRunning(script("test 2")));
    SAYS("up");
}

TEST(afterACrashTheyWaitForThePlayer) {
    begin({{"test", "notify('up')"}}, "scripts_on=test/\n");
    test::frames(400); /* the settings are saved now and then */
    seconds(20);
    CHECK(scripts::isRunning(script("test")));
    CHECK(test::game.saved.find("scripts_starting=1") != std::string::npos);
    const std::string settings = test::game.saved;
    begin({{"test", "notify('up')"}}, settings);
    seconds(30);
    SAYS("The game closed soon");
    CHECK(!scripts::isRunning(script("test")));
    scripts::setOn(script("test"), true);
    test::frames(3);
    SAYS("up");
}

TEST(whenAllGoesWellTheyStartTheNextTimeToo) {
    begin({{"test", "notify('up')"}}, "scripts_on=test/\n");
    test::frames(400);
    seconds(60);
    test::frames(400);
    const std::string settings = test::game.saved;
    CHECK(settings.find("scripts_starting=0") != std::string::npos);
    begin({{"test", "notify('again')"}}, settings);
    seconds(20);
    SAYS("again");
}

TEST(disableAllModsStopsThem) {
    run("notify('up')");
    scripts::stopAll();
    CHECK(!scripts::isRunning(script("test")));
    scripts::stopAll();
    CHECK(scripts::undoStopAll());
    test::frames(3);
    CHECK(scripts::isRunning(script("test")));
    CHECK(!scripts::undoStopAll());
}

/* --- The game --------------------------------------------------------------------------------------- */

TEST(whatAScriptMakesGoesAwayWithIt) {
    runOnStreet(R"(
        local car = world.spawnVehicle('Vapid Dominator', player.position() + vector3(5, 0, 0), 90)
        assert(car and car:exists() and car:kind() == 'vehicle', 'no car')
        local man = world.spawnPerson('Police', player.position())
        assert(man and man:kind() == 'person', 'no person')
        assert(man:enter(car, 0), 'no seat')
        assert(man:vehicle() == car, 'not in it')
        man:driveTo(vector3(100, 100, 0), 30)
        world.spawnVehicle('Vapid Dominator', player.position()):keep()
        notify('made')
    )");
    test::frames(60);
    CHECK_EQUAL(std::string(script("test").problem), "");
    SAYS("made");
    CHECK_EQUAL(Street::DriveTo::count, 1);
    CHECK_EQUAL(Street::next, 4);
    scripts::setOn(script("test"), false);
    CHECK(isGone(1));
    CHECK(isGone(2));
    CHECK(!isGone(3));
}

/* --- Money ------------------------------------------------------------------------------------------ */

namespace {

constexpr uint32_t cashBalance = 0x96f2de61;
constexpr uint32_t bankBalance = 0x545aa73a;

int64_t onHand;
int64_t inBank;
uint32_t refused = 7;
InventoryData bag;
const void *component[4] = {nullptr, nullptr, nullptr, &bag};
int32_t transaction;
bool isBankPlan;

struct {
    uint32_t id = bankBalance;
    uint32_t rest[7] = {};
} item;
alignas(8) uint8_t catalog[0xc0];
const void *catalogPointer = catalog;

void useMoney() {
    const void *const items = &item;
    const uint16_t size = 1;
    std::memcpy(catalog + 0xb0, &items, sizeof items);
    std::memcpy(catalog + 0xb8, &size, sizeof size);
    onHand = 500;
    inBank = 1'000'000;
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
    test::put(addresses::noRequest, &refused);
    test::put(addresses::itemCatalog, &catalogPointer);
    test::put(values::cashReward, 1);
    test::put(values::bankReward, 1);
    test::put(
        addresses::inventoryBalance, +[](const InventoryData * /*from*/, uint32_t /*kind*/, uint32_t account) {
            return account == cashBalance ? onHand : account == bankBalance ? inBank : 0;
        });
    test::put(
        addresses::moneyAdd, +[](uint32_t *request, InventoryData * /*to*/, const detail::Deposit *what) {
            constexpr uint32_t bankItem = 0x5a4bcfc9;
            (what->rewards->item == bankItem ? inBank : onHand) += static_cast<int64_t>(what->rewards->amount);
            *request = 1;
        });
    test::put(
        addresses::moneyPlan,
        +[](InventoryData *, uint32_t, int64_t amount, detail::Plan *out, const void *what, int32_t) {
            isBankPlan = what == &item.rest[1];
            out->stacks[0].amount = amount;
            out->stacks[0].used = 1;
            out->count = 1;
            return true;
        });
    test::put(
        addresses::moneyTransaction,
        +[](InventoryData *, int32_t, uint32_t, int32_t) -> void * { return &transaction; });
    test::put(
        addresses::moneyApply,
        +[](void *, const detail::Withdrawal *what, int32_t) { (isBankPlan ? inBank : onHand) -= what->amount; });
    test::put(addresses::moneyCommit, +[](InventoryData *, void *) { return true; });
    test::putRest(needs<Player::moneyNeeds>);
}

} // namespace

TEST(scriptsUseTheBankAccount) {
    begin({{"test", R"(
        assert(player.bank() == 1000000, 'balance')
        assert(player.takeBank(250000), 'take')
        assert(player.bank() == 750000, 'after taking')
        assert(not player.takeBank(750001), 'more than there is')
        assert(player.addBank(300000), 'add')
        assert(not player.addBank(300001), 'more than the game takes at once')
        assert(player.bank() == 1050000, 'after adding')
        assert(not player.addBank(0) and not player.takeBank(0), 'nothing')
        assert(player.money() == 500, 'the cash stays')
    )"}});
    useMoney();
    scripts::setOn(script("test"), true);
    test::frames(3);
    CHECK_EQUAL(std::string(script("test").problem), "");
    CHECK_EQUAL(inBank, 1'050'000);
    CHECK_EQUAL(onHand, 500);
}

TEST(aFullBankAccountTakesNoMore) {
    begin({{"test", R"(
        assert(not player.addBank(1001), 'too much')
        assert(player.addBank(1000), 'just enough')
        assert(not player.addBank(1), 'full')
    )"}});
    useMoney();
    inBank = 1'999'000;
    scripts::setOn(script("test"), true);
    test::frames(3);
    CHECK_EQUAL(std::string(script("test").problem), "");
    CHECK_EQUAL(inBank, 2'000'000);
}

TEST(aScriptThatStopsWhileItWaitsForACar) {
    runOnStreet("world.spawnVehicle('Vapid Dominator', player.position()) notify('made')");
    scripts::setOn(script("test"), false);
    test::frames(60);
    CHECK(!saysHelp("made"));
    for (int32_t slot = 1; slot < Street::next; slot++) {
        CHECK(isGone(slot));
    }
}

TEST(wrongKindsAreErrors) {
    runOnStreet(R"(
        local car = world.spawnVehicle('Vapid Dominator', player.position())
        assert(not pcall(car.attack, car))
        assert(not pcall(player.entity().repair, player.entity()))
        car:remove()
        assert(not car:exists() and tostring(car) == 'gone')
        car:repair() car:explode() car:push(vector3(0, 0, 9))
        notify('fine')
    )");
    test::frames(40);
    CHECK_EQUAL(std::string(script("test").problem), "");
    SAYS("fine");
}

/* Whatever a script gives to the functions, the game goes on. */
TEST(noFunctionBreaksOnStrangeValues) {
    runOnStreet(R"(
        local car = world.spawnVehicle('Vapid Dominator', player.position())
        local man = world.spawnPerson('Police', player.position())
        local mark = world.mark(player.position())
        local row = menu.toggle('row')
        local list = menu.choice('list', {'a', 'b'})
        local inf, nan = 1 / 0, 0 / 0
        local values = {car, man, player.entity(), mark, row, list, vector3(1, 2, 3), vector3(inf, nan, -inf), {},
                        {x = 1}, {name = 'a', report = 'b', people = 99}, 0, -1, 1, 1e300, -1e300, inf, nan,
                        math.mininteger, math.maxinteger, '', 'left', ('x'):rep(3000), '%s%n', true, false, print, nil}
        local count = 28
        local calls = {}
        local skipped = {stop = true, Wait = true}
        local function gather(name, list)
            for key, value in pairs(list) do
                if type(value) == 'function' and not (name == 'script' and key == 'stop') then
                    calls[#calls + 1] = value
                end
            end
        end
        for _, name in ipairs{'world', 'names', 'player', 'draw', 'input', 'menu', 'storage', 'script', 'ui'} do
            gather(name, _G[name])
        end
        for _, one in ipairs{car, mark, row, vector3(1, 1, 1)} do
            gather('', getmetatable(one).__index)
            gather('', getmetatable(one))
        end
        for _, name in ipairs{'notify', 'print', 'vector3', 'emit', 'on', 'SetTimeout'} do
            calls[#calls + 1] = _G[name]
        end
        local seed = 12345
        local function next()
            seed = (seed * 1103515245 + 12345) & 0x7fffffff
            return values[(seed >> 8) % count + 1]
        end
        Wait(1000)
        local made = 0
        local function try(...)
            local values = table.pack(...)
            while not pcall(CreateThread, function() made = made + 1 pcall(table.unpack(values, 1, values.n)) end) do
                Wait(0) -- the others still wait for something
            end
        end
        for round = 1, 12 do
            for _, call in ipairs(calls) do
                try(call, next(), next(), next(), next(), next(), next())
                try(call, car, next(), next())
                try(call, man, next(), next())
                try(call, vector3(1, 2, 3), next(), next())
                Wait(0)
            end
        end
        for i = 1, 50 do Wait(0) end
        assert(made == 12 * 4 * #calls and #calls > 125, 'only ' .. made)
        error('survived')
    )");
    test::frames(60);
    /* From here on the game refuses to make anything, as the street has no room for so much. */
    test::remove(addresses::vehicleCreate);
    test::remove(addresses::personCreate);
    for (int32_t i = 0; i < 6000 && !hasProblem("survived"); i++) {
        test::game.clock += 50'000;
        test::frame();
    }
    CHECK_EQUAL(std::string(script("test").problem).substr(0, 5), "test:");
    CHECK(hasProblem("survived"));
    CHECK_EQUAL(script("test").errors, 1);
    test::openMenu();
    CHECK(test::choose("Vexx Menu"));
    CHECK(test::choose("Vexx Scripts"));
    scripts::setOn(script("test"), false);
    test::frames(3);
}

TEST(marksStayUntilTheScriptEnds) {
    begin({{"test", R"(
        local mark = world.mark(vector3(10, 20, 30))
        SetTimeout(2000, function() mark:move(vector3(50, 0, 0)) end)
        SetTimeout(4000, function() mark:remove() mark:remove() end)
    )"}});
    using Add = test::Recorded<menu::natives::mapMarkAdd>;
    using Move = test::Recorded<menu::natives::mapMarkMove>;
    Add::use();
    Add::result = 77;
    Move::use();
    Move::result = 1;
    scripts::setOn(script("test"), true);
    test::frames(3);
    CHECK_EQUAL(Add::count, 1);
    CHECK_EQUAL(Add::argument<Vec3>(1).x, 10.0F);
    seconds(3);
    CHECK_EQUAL(Move::argument<Vec3>(1).x, 50.0F);
    seconds(2);
    const int32_t moves = Move::count;
    seconds(1);
    CHECK_EQUAL(Move::count, moves);
}

TEST(scriptsWriteOnTheScreen) {
    run(R"(
        CreateThread(function()
            while true do
                Wait(0)
                draw.text('Score 5', 0.5, 0.1, 80, 0xFF0000, 'center')
                if input.held('l1') then draw.text('held', 0.1, 0.5) end
            end
        end)
    )");
    CHECK(test::shows("Score 5"));
    CHECK(!test::shows("held"));
    test::frame(buttons::l1);
    test::frame(buttons::l1);
    CHECK(test::shows("held"));
    CHECK_EQUAL(std::string(script("test").problem), "");
}

/* A row of a script that was switched off has nothing to say any more. */
TEST(theActiveModsNameTheScripts) {
    run("menu.toggle('Own row', true)");
    test::openMenu();
    CHECK(test::choose("Settings Menu"));
    CHECK(test::choose("Active mods"));
    CHECK(test::shows("Vexx Scripts"));
    CHECK(!test::shows("Own row"));
    test::press(buttons::circle);
    CHECK(test::choose("Disable all mods"));
    test::frames(2);
    CHECK(!scripts::isRunning(script("test")));
    CHECK(test::choose("Undo: disable all mods"));
    test::frames(3);
    CHECK(scripts::isRunning(script("test")));
}

/* --- The guide -------------------------------------------------------------------------------------- */

namespace {

std::string guide() {
    std::ifstream file("menu/docs/SCRIPTS.md");
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

} // namespace

/* Each example runs for a while, and nothing goes wrong. */
TEST(theExamplesOfTheGuideWork) {
    const std::string text = guide();
    const std::string start = "```lua\n";
    int32_t examples = 0;
    for (size_t at = text.find(start); at != std::string::npos; at = text.find(start, at + 1)) {
        const size_t begin = at + start.size();
        const std::string example = text.substr(begin, text.find("```", begin) - begin);
        runOnStreet(example);
        seconds(12);
        if (script("test").problem[0] != '\0') {
            check::fail(__FILE__, __LINE__, example + script("test").problem);
        }
        scripts::setOn(script("test"), false);
        examples++;
    }
    CHECK(examples >= 8);
}

/* What the guide says is there, and what is there the guide says. */
TEST(theGuideHasAllFunctions) {
    begin({{"test", R"(
        local list = {}
        for _, name in ipairs{'menu', 'world', 'names', 'player', 'draw', 'input', 'storage', 'script', 'ui'} do
            for key in pairs(_G[name]) do list[#list + 1] = name .. '.' .. key end
        end
        for _, one in ipairs{world.mark(vector3(0, 0, 0)), menu.section('x'), player.entity()} do
            for key in pairs(getmetatable(one).__index) do list[#list + 1] = key .. '(' end
        end
        error(table.concat(list, ' '))
    )"}});
    static char all[8000];
    test::frames(2);
    /* The menu cuts a problem off, so the script is run without it. */
    lua_State *const state = openLua(scripts::mostMemory);
    *static_cast<scripts::Script **>(lua_getextraspace(state)) = &script("test");
    CHECK(runLua(
        state,
        [](lua_State *lua) {
            scripts::addBasics(lua);
            scripts::addEntities(lua);
            scripts::addMenu(lua);
            scripts::addWorld(lua);
            scripts::addPlayer(lua);
            scripts::addScreen(lua);
            scripts::addPictures(lua);
            scripts::addDuty(lua);
            return 0;
        },
        nullptr, all));
    CHECK(!runLua(
        state,
        [](lua_State *lua) {
            const List<const char> text = ScriptFiles::text(0);
            luaL_loadbuffer(lua, text.begin(), static_cast<size_t>(text.size()), "=x");
            lua_call(lua, 0, 0);
            return 0;
        },
        nullptr, all));
    closeLua(state);
    scripts::removeRows(script("test"));
    scripts::clearWorld(script("test"));
    const std::string text = guide();
    std::stringstream names(all);
    std::string name;
    int32_t functions = 0;
    while (names >> name) {
        if (name.find('.') == std::string::npos && name.find('(') == std::string::npos) {
            continue;
        }
        functions++;
        if (text.find(name) == std::string::npos) {
            check::fail(__FILE__, __LINE__, "the guide does not have " + name);
        }
    }
    CHECK(functions > 100);
}

/* For trying a script without a console: VEXX_SCRIPT=heist.lua build/tests/menu. It presses each row a few times. */
TEST(theScriptOfWhoeverRunsThis) {
    const char *const path = std::getenv("VEXX_SCRIPT");
    if (!path) {
        return;
    }
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    runOnStreet(text.str());
    test::putRest(needs<Player::teleportNeeds, propNeeds, Player::wantedNeeds, roadNeeds>);
    seconds(5);
    static Item rows[scripts::mostRowsOfScript];
    std::string problems;
    const auto look = [&problems](const char *when) {
        if (script("test").problem[0] != '\0') {
            problems += std::string(when) + ": " + script("test").problem + "\n";
            script("test").problem[0] = '\0';
        }
    };
    look("at the start");
    const int32_t size = scripts::writeRows(script("test"), rows);
    for (int32_t round = 0; round < 2; round++) {
        for (const Item &row : List<const Item>(rows, size)) {
            if (row.kind() == ItemKind::Action) {
                row.action()(row);
            } else if (row.kind() == ItemKind::Toggle) {
                row.toggle() = !row.toggle();
                row.changeFunction()(row);
            } else if (row.kind() == ItemKind::Choice || row.kind() == ItemKind::Number) {
                row.changeFunction()(row);
            }
            seconds(20);
            look(row.label());
            std::printf("%-30s %s\n", row.label(), test::game.help.c_str());
        }
    }
    scripts::setOn(script("test"), false);
    std::printf("%s", problems.c_str());
}
