#include "misc/film_look_file.hpp"

#include "misc/screen_effects.hpp"
#include "ol_version.hpp"

using namespace ol;

namespace {

/* A part of the file. */
struct Part {
    const char *text;
    size_t length;

    static constexpr bool isBlank(char letter) { return letter == ' ' || letter == '\t' || letter == '\r'; }

    [[nodiscard]] Part trimmed() const {
        Part part = *this;
        while (part.length > 0 && isBlank(part.text[0])) {
            part.text++;
            part.length--;
        }
        while (part.length > 0 && isBlank(part.text[part.length - 1])) {
            part.length--;
        }
        return part;
    }

    [[nodiscard]] Part after(size_t count) const {
        return count < length ? Part{.text = text + count, .length = length - count} : Part{.text = text, .length = 0};
    }

    /* Up to one of these letters, or all of it. */
    [[nodiscard]] Part until(const char *letters) const {
        for (size_t i = 0; i < length; i++) {
            for (const char *letter = letters; *letter; letter++) {
                if (text[i] == *letter) {
                    return {.text = text, .length = i};
                }
            }
        }
        return *this;
    }

    /* Small and large letters are the same. */
    [[nodiscard]] bool is(const char *word) const {
        const auto small = [](char letter) {
            return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
        };
        size_t i = 0;
        while (i < length && word[i] && small(text[i]) == word[i]) {
            i++;
        }
        return i == length && !word[i];
    }
};

/* How many bytes the letter there has in UTF-8, or 0 when it is none. */
size_t letterSize(const char *text, size_t length) {
    const auto first = static_cast<uint8_t>(text[0]);
    if (first < 0x80) {
        return 1;
    }
    size_t size = first < 0xE0 ? 2 : 3;
    size = first < 0xF0 ? size : 4;
    if (first < 0xC2 || first > 0xF4 || size > length) {
        return 0;
    }
    for (size_t i = 1; i < size; i++) {
        if ((static_cast<uint8_t>(text[i]) & 0xC0U) != 0x80U) {
            return 0;
        }
    }
    return size;
}

/* False when it is not a number. One with a fraction is rounded. */
bool readNumber(const Part &value, const IntRange &range, int32_t &out) {
    float number = 0.0F;
    if (!parseFloat(value.text, value.length, number)) {
        return false;
    }
    const float within = clamp(number, static_cast<float>(range.min), static_cast<float>(range.max));
    out = static_cast<int32_t>(within + (within < 0.0F ? -0.5F : 0.5F));
    return true;
}

/* The file says what is there, and the look what is gone. */
bool readSwitch(const Part &value, bool &isGone) {
    const bool isOn = value.is("on") || value.is("yes") || value.is("1");
    if (!isOn && !value.is("off") && !value.is("no") && !value.is("0")) {
        return false;
    }
    isGone = !isOn;
    return true;
}

bool readFilter(const Part &value, uint32_t &filter) {
    char name[64];
    copyText(name, sizeof name, value.text, value.length);
    const CatalogEntry *const effect = findScreenEffect(name);
    if (!effect) {
        return false;
    }
    filter = static_cast<uint32_t>(effect->id);
    return true;
}

/* Returns whether it is a value of the look. */
bool readValue(const Part &key, const Part &value, FilmLook &look) {
    for (const LookNumber &each : lookNumbers) {
        if (key.is(each.key)) {
            return readNumber(value, *each.range, look.*each.number);
        }
    }
    if (key.is("vignette")) {
        return readSwitch(value, look.noVignette);
    }
    if (key.is("dark_edges")) {
        return readSwitch(value, look.noDarkEdges);
    }
    if (key.is("filter")) {
        return readFilter(value, look.filter);
    }
    return key.is("filter_strength") && readNumber(value, lookRanges::filter, look.filterStrength);
}

void readLine(const Part &line, FilmLookFile &out) {
    const Part key = line.until("=");
    if (key.length == line.length) {
        out.skipped++;
        return;
    }
    const Part name = key.trimmed();
    const Part whole = line.after(key.length + 1).trimmed(); /* a name may have a # in it */
    if (name.is("name")) {
        copyLookName(out.name, whole.text, whole.length);
    } else if (name.is("author")) {
        copyLookName(out.author, whole.text, whole.length);
    } else if (readValue(name, whole.until(";#").trimmed(), out.look)) {
        out.used++;
    } else {
        out.skipped++;
    }
}

} // namespace

void copyLookName(char (&out)[lookNameSize], const char *name, size_t length) {
    char fine[lookNameSize * 2] = {};
    TextWriter writer(fine);
    for (size_t i = 0; i < length && !writer.isFull();) {
        const size_t size = letterSize(name + i, length - i);
        if (size == 0) {
            writer.append('?');
            i++;
        } else if (const char letter = name[i]; letter == '~' || letter == '<' || letter == '>' || letter == '\0') {
            writer.append('-');
            i++;
        } else {
            for (size_t part = 0; part < size; part++) {
                writer.append(name[i++]);
            }
        }
    }
    copyText(out, fine);
}

FilmLookFile readFilmLook(List<const char> text) {
    constexpr char mark[] = "\xEF\xBB\xBF"; /* some editors put it in front */
    constexpr size_t markLength = sizeof mark - 1;
    FilmLookFile out;
    Part rest = {.text = text.begin(), .length = static_cast<size_t>(text.size())};
    if (rest.length >= markLength && sameBytes(rest.text, mark, markLength)) {
        rest = rest.after(markLength);
    }
    while (rest.length > 0) {
        const Part whole = rest.until("\n");
        const Part line = whole.trimmed();
        const char first = line.length > 0 ? line.text[0] : ';';
        if (first != ';' && first != '#' && first != '[') {
            readLine(line, out);
        }
        rest = rest.after(whole.length + 1);
    }
    if (out.look.filter == 0) {
        out.look.filterStrength = lookRanges::filter.initial;
    }
    return out;
}

void writeFilmLook(const FilmLookFile &file, TextWriter &out) {
    const FilmLook &look = file.look;
    out.append("; A film look for ", version::menuName, ". Put it into ", files::looks, "\n[look]\n");
    out.append("name = ", file.name, "\nauthor = ", file.author, "\n");
    const IntRange *range = nullptr;
    for (const LookNumber &each : lookNumbers) {
        if (each.range != range) {
            range = each.range;
            out.append("\n; ", range->min, " to ", range->max, ", and ", range->initial, " changes nothing\n");
        }
        out.append(each.key, " = ", look.*each.number, "\n");
    }
    out.append("\n; on, or off to take it away\n");
    out.append("vignette = ", look.noVignette ? "off" : "on", "\n");
    out.append("dark_edges = ", look.noDarkEdges ? "off" : "on", "\n");
    if (const CatalogEntry *const filter = findScreenEffect(look.filter)) {
        out.append("\n; one of the screen effects in the menu\n");
        out.append("filter = ", filter->name, "\nfilter_strength = ", look.filterStrength, "\n");
    }
}
