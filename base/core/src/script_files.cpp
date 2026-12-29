#include "ol/script_files.hpp"

#include "core/host.hpp"
#include "core/script_files.hpp"

namespace ol {

namespace {

constinit uint32_t changesSeen = 0;

ScriptBox &box() {
    return host()->shared->scripts;
}

uint32_t load(const uint32_t &place) {
    return __atomic_load_n(&place, __ATOMIC_ACQUIRE);
}

} // namespace

static_assert(ScriptFiles::most == ScriptBox::mostScripts);
static_assert(ScriptFiles::nameSize == ScriptBox::nameSize);
static_assert(uint32_t{ScriptFiles::mostText} == ScriptBox::mostText);

void resetScriptFiles() {
    changesSeen = 0;
}

void ScriptFiles::read() {
    changesSeen = load(box().changes);
    __atomic_store_n(&box().wanted, load(box().list) + 1, __ATOMIC_RELEASE);
}

bool ScriptFiles::isReading() {
    return load(box().list) != box().wanted;
}

bool ScriptFiles::haveChanged() {
    return load(box().changes) != changesSeen;
}

int32_t ScriptFiles::count() {
    const auto scripts = static_cast<int32_t>(isReading() ? 0 : box().count);
    return clamp<int32_t>(scripts, 0, most);
}

const char *ScriptFiles::name(int32_t script) {
    return script >= 0 && script < count() ? box().files[script].name : "";
}

List<const char> ScriptFiles::text(int32_t script) {
    if (script < 0 || script >= count() || problem(script) != Problem::None) {
        return {};
    }
    const ScriptBox::File &file = box().files[script];
    return {box().text + file.start, static_cast<int32_t>(file.size)};
}

ScriptFiles::Problem ScriptFiles::problem(int32_t script) {
    if (script < 0 || script >= count()) {
        return Problem::NotReadable;
    }
    const ScriptBox::File &file = box().files[script];
    if (file.start > ScriptBox::textSize || file.size > ScriptBox::textSize - file.start) {
        return Problem::NotReadable;
    }
    return static_cast<Problem>(file.problem);
}

} // namespace ol
