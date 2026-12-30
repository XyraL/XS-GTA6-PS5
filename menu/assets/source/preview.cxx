/* Runs the menu with the test stand-ins and writes what it draws as JSON, for preview.mjs. Not part of the payload.
 * Usage: preview <texts.txt>, with the widths of letters. Reads scenes from stdin: "name|settings with ;|steps". */
#include "fake_files.hpp"
#include "fake_gfx.hpp"
#include "fake_mod_room.hpp"
#include "game.hpp"

#include "scripts/script.hpp"
#include "scripts/scripts.hpp"

#include "ol_loader/builds.hpp"

#include "ol/gfx.hpp"
#include "ol/ol.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <sys/mman.h>

using namespace ol;

namespace {

using Invoke = uint8_t(void *, gfx::Value *, const char *, const gfx::Value *, uint32_t, uint64_t);
using SetMember = uint8_t(void *, uint64_t, const char *, gfx::Value *, uint32_t, uint32_t);
using GetMember = uint8_t(void *, uint64_t, const char *, gfx::Value *, uint32_t, uint32_t);
using InvokeMember = uint8_t(void *, uint64_t, gfx::Value *, const char *, gfx::Value *, uint32_t);

Invoke *oldInvoke;
SetMember *oldSet;
GetMember *oldGet;
InvokeMember *oldCall;

struct Record {
    std::string className;
    std::string commands; /* JSON, separated by commas */
    std::vector<double> array;
    std::vector<double> matrix;
    uint64_t owner = 0; /* of a transform */
    uint64_t mask = 0;
    std::string url;
    double tint[3] = {1, 1, 1};
    int picture = 0;
    bool visible = true;
};
std::map<uint64_t, Record> records;
std::map<std::string, std::vector<double>> widths; /* by font, of the letters from ' ' to '~', for a size of 1 */

bool isObject(const gfx::Value &value) {
    return (uint32_t(value.type) & 0x40U) != 0;
}
double number(const gfx::Value &value) {
    return value.type == gfx::Value::Type::Bool ? double(value.data & 1) : __builtin_bit_cast(double, value.data);
}

uint8_t invoke(void *context, gfx::Value *result, const char *name, const gfx::Value *args, uint32_t count,
               uint64_t extra) {
    const uint8_t done = oldInvoke(context, result, name, args, count, extra);
    if (done)
        records[result->data] = {.className = name};
    return done;
}

uint8_t setMember(void *context, uint64_t object, const char *name, gfx::Value *value, uint32_t a, uint32_t b) {
    Record &record = records[object];
    const std::string_view member = name;
    if (member == "mask" && isObject(*value))
        record.mask = value->data;
    if (member == "visible")
        record.visible = number(*value) != 0;
    if (member == "url")
        record.url = reinterpret_cast<const char *>(value->data);
    if (member == "colorTransform") {
        std::map<std::string, double> &from = fakeGfx.objects[value->data].numbers;
        double *tint = records[record.owner].tint;
        tint[0] = from["redMultiplier"], tint[1] = from["greenMultiplier"], tint[2] = from["blueMultiplier"];
    }
    return oldSet(context, object, name, value, a, b);
}

double textWidth(const std::string &html) {
    double width = 0, size = 0;
    const std::vector<double> *font = nullptr;
    for (size_t i = 0; i < html.size(); i++) {
        if (html[i] == '<') {
            const size_t end = html.find('>', i);
            const std::string tag = html.substr(i, end - i);
            if (const size_t face = tag.find("$font"); face != std::string::npos)
                font = &widths[tag.substr(face + 5, tag.find('"', face) - face - 5)];
            if (const size_t place = tag.find("size=\""); place != std::string::npos)
                size = atof(&tag[place + 6]);
            i = end;
        } else if (font && html[i] == '&') {
            i = html.find(';', i), width += (*font)['&' - 32] * size;
        } else if (font && html[i] >= 32 && html[i] < 127) {
            width += (*font)[size_t(html[i] - 32)] * size;
        }
    }
    return width;
}

uint8_t getMember(void *context, uint64_t object, const char *name, gfx::Value *out, uint32_t a, uint32_t b) {
    const std::string_view member = name;
    if (member == "textWidth") {
        *out = gfx::Value(textWidth(fakeGfx.objects[object].html));
        return 1;
    }
    const uint8_t done = oldGet(context, object, name, out, a, b);
    if (member == "transform")
        records[out->data].owner = object;
    return done;
}

uint8_t call(void *context, uint64_t object, gfx::Value *result, const char *name, gfx::Value *args, uint32_t count) {
    Record &record = records[object];
    const std::string_view member = name;
    if (member == "clear")
        record.commands.clear();
    if (member == "load")
        record.url = records[args[0].data].url;
    if (member == "initializePress")
        record.picture = int(number(args[0]));
    if (member == "push")
        for (uint32_t i = 0; i < count; i++)
            record.array.push_back(isObject(args[i]) ? 0 : number(args[i]));
    if (member == "splice") {
        record.array.clear();
        for (uint32_t i = 2; i < count; i++)
            record.array.push_back(number(args[i]));
    }
    if (member == "createGradientBox") {
        record.matrix.clear();
        for (uint32_t i = 0; i < count; i++)
            record.matrix.push_back(number(args[i]));
    }
    if (member.starts_with("draw") || member == "moveTo" || member == "lineTo" || member.starts_with("begin") ||
        member == "endFill") {
        std::ostringstream out;
        out.precision(12);
        out << (record.commands.empty() ? "" : ",") << "[\"" << member << '"';
        if (member == "beginGradientFill") {
            for (int i = 1; i <= 2; i++)
                out << ",[" << records[args[i].data].array.at(0) << ',' << records[args[i].data].array.at(1) << ']';
            const std::vector<double> &m = records[args[4].data].matrix;
            out << ",[" << m.at(0) << ',' << m.at(1) << ',' << m.at(2) << ',' << m.at(3) << ',' << m.at(4) << ']';
        } else {
            for (uint32_t i = 0; i < count; i++)
                out << ',' << number(args[i]);
        }
        out << ']';
        record.commands += out.str();
    }
    return oldCall(context, object, result, name, args, count);
}

std::string quoted(const std::string &text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\')
            out += '\\';
        out += letter;
    }
    return out + '"';
}

void write(uint64_t object, std::ostream &out) {
    const FakeObject &fake = fakeGfx.objects[object];
    const Record &record = records[object];
    const auto of = [&](const char *name, double other) {
        const auto found = fake.numbers.find(name);
        return found == fake.numbers.end() ? other : found->second;
    };
    out << "{\"id\":" << object << ",\"class\":" << quoted(record.className) << ",\"visible\":" << record.visible
        << ",\"x\":" << of("x", 0) << ",\"y\":" << of("y", 0) << ",\"w\":" << of("width", 0)
        << ",\"h\":" << of("height", 0) << ",\"scale\":" << of("scaleX", 1) << ",\"mask\":" << record.mask
        << ",\"picture\":" << record.picture << ",\"url\":" << quoted(record.url) << ",\"tint\":[" << record.tint[0]
        << ',' << record.tint[1] << ',' << record.tint[2] << "],\"html\":" << quoted(fake.html) << ",\"draw\":["
        << record.commands << "],\"children\":[";
    for (size_t i = 0; i < fake.children.size(); i++) {
        out << (i ? "," : "");
        write(fake.children[i], out);
    }
    out << "]}";
}

template <typename T, typename Id> void wrap(T *&old, Id place, T *next) {
    old = place.template function<T>();
    test::put(place, next);
}

void start(const char *settings) {
    test::startWithoutHud(settings);
    FakeFiles::clear();
    FakeModRoom::use();
    records.clear();
    wrap(oldInvoke, addresses::gfxInvoke, invoke);
    wrap(oldSet, addresses::gfxSetMember, setMember);
    wrap(oldGet, addresses::gfxGetMemberObj, getMember);
    wrap(oldCall, addresses::gfxInvokeMember, call);
    gfx::init();
    /* Rows whose natives are not known would be grey. */
    /* Each address gets a page that can be read as almost nothing, and called. */
    constexpr size_t page = 4096;
    static auto *const pages = static_cast<uint8_t *>(mmap(
        nullptr, (offsetCount + 2) * page, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    std::memset(pages, 0, (offsetCount + 2) * page);
    for (uint32_t i = 0; i < offsetCount; i++) {
        const loader::OffsetKind kind = loader::offsetEntries[i].kind;
        if (test::game.host.offsets[i] != unknownOffset || kind == loader::OffsetKind::Value ||
            i == addresses::codeEnd.index) /* a wrong end of the code makes the movies look broken */
            continue;
        uint8_t *const place = pages + ((i + 1) * page);
        *place = 0xC3; /* ret */
        test::game.host.offsets[i] = kind == loader::OffsetKind::Native
                                         ? reinterpret_cast<uintptr_t>(+[](NativeContext *) {})
                                         : reinterpret_cast<uintptr_t>(place);
    }
    /* Numbers are not filled in above, and without these a few rows would be grey, as those about cash and animals. */
    test::put(values::cashReward, 1);
    test::put(values::bankReward, 1);
    test::put(values::archetypeSpecies, 0x264);
    constexpr uint64_t anywhere = 0x100; /* nothing is switched on, so that they are never used */
    for (const ValueId id : {menu::values::gameCameraView, menu::values::pictureGlow, menu::values::pictureLamps,
                             menu::values::pictureLights}) {
        test::put(id, anywhere);
    }
    /* The pictures themselves are for preview.mjs. */
    test::game.host.headerCount = Host::mostHeaders;
    for (Picture &header : test::game.host.headers)
        header = test::game.host.footer;
    test::game.hud = new FakeMovie(FakeMovie::hudPath, 10);
    test::game.isHudVisible = true;
    test::game.hud->render(FakeMovie::readyRenders);
}

/* A script as if it were in the folder, and switched on. */
void giveScript(const std::string &path) {
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    test::frame();
    ScriptBox &box = test::game.host.shared->scripts;
    ScriptBox::File &one = box.files[0];
    one = {};
    std::string name = path.substr(path.rfind('/') + 1);
    name.resize(name.rfind('.'));
    std::strcpy(one.name, name.c_str());
    one.size = static_cast<uint32_t>(text.str().size());
    std::memcpy(box.text, text.str().data(), one.size);
    box.count = 1;
    box.list = box.wanted;
    test::frames(2);
    scripts::setOn(scripts::all[0], true);
    test::frames(5);
}

void step(const std::string &text) {
    static const std::map<std::string, uint32_t> buttonsOf = {
        {"up", buttons::padUp}, {"down", buttons::padDown}, {"left", buttons::padLeft}, {"right", buttons::padRight},
        {"l1", buttons::l1},    {"r1", buttons::r1},        {"x", buttons::cross},      {"o", buttons::circle}};
    if (text.rfind("script:", 0) == 0)
        return giveScript(text.substr(7));
    if (text.rfind("xml:", 0) == 0) /* an empty file in the folder, before its page is opened */
        return void(FakeFiles::xml()[text.substr(4)] = " ");
    if (text.rfind("mod:", 0) == 0)
        return void(FakeFiles::mods()[text.substr(4)] = " ");
    if (text == "open")
        return test::openMenu();
    if (text[0] == '+')
        return FakeFiles::frames(atoi(&text[1]));
    if (const auto button = buttonsOf.find(text); button != buttonsOf.end())
        return test::press(button->second);
    if (text[0] == '>') { /* the section with this title */
        for (int i = 0; i < 20 && !test::shows((">" + text.substr(1) + "<").c_str()); i++)
            test::press(buttons::r1);
        return;
    }
    const bool only = text[0] == '=';
    if (only ? !test::select(&text[1]) : !test::choose(text.c_str()))
        std::cerr << "no row " << text << '\n';
}

} // namespace

int main(int /*count*/, char **args) {
    std::ifstream file(args[1]);
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string font;
        in >> font;
        for (double width = 0; in >> width;)
            widths[font].push_back(width);
    }
    std::cout << "[";
    bool isFirst = true;
    for (std::string line; std::getline(std::cin, line);) {
        const size_t a = line.find('|'), b = line.find('|', a + 1);
        std::string settings = line.substr(a + 1, b - a - 1);
        for (char &letter : settings)
            letter = letter == ';' ? '\n' : letter;
        start(settings.c_str());
        std::istringstream steps(line.substr(b + 1));
        for (std::string text; std::getline(steps, text, ',');) {
            for (char &letter : text)
                letter = letter == '~' ? ',' : letter; /* in the name of a row */
            step(text);
        }
        std::cout << (isFirst ? "" : ",\n") << "{\"name\":" << quoted(line.substr(0, a)) << ",\"root\":";
        write(0, std::cout);
        std::cout << "}";
        isFirst = false;
    }
    std::cout << "]\n";
    std::cout.flush();
    std::_Exit(0);
}
