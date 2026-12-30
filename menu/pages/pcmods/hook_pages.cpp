#include "pcmods/mod.hpp"

/* Pages that mods add to the menu, with the functions that ViceHook has for that. */

using namespace ol;

namespace pcMods {

namespace {

constexpr int32_t mostRows = 160; /* of all pages */
constexpr int32_t mostRowsOfPage = 40;
constexpr int32_t mostChoices = 16;

enum class RowKind : int32_t { Action, Toggle, Choice, Slider, Link, Info };

using Callback = void OL_PC(int32_t page, int32_t row, int32_t value, void *data);

/* What a mod gives us. */
struct WantedRow {
    uint32_t size;
    RowKind kind;
    const char *label;
    const char *options;
    int32_t value;
    int32_t min;
    int32_t max;
    int32_t step;
    int32_t link;
    Callback *callback;
    void *data;
};
static_assert(sizeof(WantedRow) == 0x40, "it must be as mods know it");

struct ModPage {
    int32_t owner = noPcMod;
    char title[64] = {};
    bool isLinked = false;
    int32_t rows = 0;
    Page page;
};

struct Row {
    int32_t page = -1; /* -1 for a free one */
    int32_t number = 0;
    RowKind kind = RowKind::Info;
    bool isUsed = false; /* by the player, and the mod does not know yet */
    char label[64] = {};
    char options[200] = {};
    const char *names[mostChoices + 1] = {};
    int32_t value = 0;
    bool on = false;
    IntRange range = {.step = 0};
    int32_t link = -1;
    Callback *callback = nullptr;
    void *data = nullptr;
};

constinit ModPage pages[mostPages];
constinit Row rows[mostRows];

/* Of the page that is open. */
Item items[mostRowsOfPage];

/* Mods count pages from 1. */
ModPage *findPage(int32_t id) {
    const bool isInside = id > 0 && id <= mostPages;
    return isInside && pages[id - 1].owner == callingPcMod() ? &pages[id - 1] : nullptr;
}

Row *findRow(int32_t page, int32_t number) {
    for (Row &row : rows) {
        if (row.page == page && row.number == number) {
            return &row;
        }
    }
    return nullptr;
}

/* The mod gets to know it in the next frame. */
void use(const Item &item) {
    const auto place = &item.context<Row>() - rows;
    if (place >= 0 && place < mostRows && rows[place].page >= 0) {
        rows[place].isUsed = true;
    }
}

Item itemOf(Row &row) {
    switch (row.kind) {
    case RowKind::Action:
        return Action(row.label, use).with(&row);
    case RowKind::Toggle:
        return Toggle(row.label, row.on).onChange(use).with(&row);
    case RowKind::Choice:
        return Choice(row.label, row.value, row.names).onChange(use).with(&row);
    case RowKind::Slider:
        return Number(row.label, row.value, row.range, "").onChange(use).with(&row);
    case RowKind::Link:
        return Submenu(row.label, pages[row.link].page);
    case RowKind::Info:
        break;
    }
    return Info(row.label, nullptr).showing("");
}

void open(const Page &page) {
    for (int32_t i = 0; i < mostPages; i++) {
        pages[i].page.items = {};
        if (&pages[i].page != &page) {
            continue;
        }
        int32_t size = 0;
        for (int32_t number = 0; number < pages[i].rows && size < mostRowsOfPage; number++) {
            if (Row *const row = findRow(i, number)) {
                items[size++] = itemOf(*row);
            }
        }
        pages[i].page.items = {items, size};
    }
}

int32_t OL_PC menuPageAdd(void * /*module*/, const char *title) {
    if (!title || *title == '\0') {
        return 0;
    }
    for (int32_t i = 0; i < mostPages; i++) {
        ModPage &page = pages[i];
        if (page.owner == noPcMod) {
            page = {.owner = callingPcMod()};
            copyText(page.title, title);
            page.page.title = page.title;
            page.page.opened = open;
            changeList();
            return i + 1;
        }
    }
    return 0;
}

/* The names of a choice have line breaks in between. */
void readOptions(Row &row, const char *options) {
    size_t length = 0;
    for (; options[length] != '\0' && length + 1 < sizeof row.options; length++) {
        row.options[length] = options[length] == '\n' ? '\0' : options[length];
    }
    row.options[length] = '\0';
    int32_t size = 0;
    for (size_t start = 0; start < length && size < mostChoices;) {
        row.names[size++] = row.options + start;
        start += textLength(row.options + start) + 1;
    }
    row.names[size] = nullptr;
}

void setValue(Row &row, int32_t value) {
    if (row.kind == RowKind::Slider) {
        value = clamp(value, row.range.min, row.range.max);
    } else if (row.kind == RowKind::Choice) {
        value = clamp(value, 0, Names(row.names).size() - 1);
    }
    row.value = value;
    row.on = value != 0;
}

int32_t OL_PC menuItemAdd(int32_t id, const WantedRow *wanted) {
    ModPage *const page = findPage(id);
    Row *const free = findRow(-1, 0);
    if (!page || !wanted || !wanted->label || !free || page->rows == mostRowsOfPage || wanted->kind < RowKind::Action ||
        wanted->kind > RowKind::Info) {
        return -1;
    }
    Row &row = *free;
    row = {};
    row.kind = wanted->kind;
    copyText(row.label, wanted->label);
    if (row.kind == RowKind::Choice) {
        readOptions(row, wanted->options ? wanted->options : "");
        if (!row.names[0]) {
            return -1;
        }
    } else if (row.kind == RowKind::Slider) {
        const int32_t max = wanted->max > wanted->min ? wanted->max : wanted->min + 1;
        row.range = {
            .min = wanted->min, .max = max, .step = wanted->step > 0 ? wanted->step : 1, .initial = wanted->min};
    } else if (row.kind == RowKind::Link) {
        ModPage *const other = findPage(wanted->link);
        if (!other) {
            return -1;
        }
        other->isLinked = true;
        row.link = wanted->link - 1;
        changeList();
    }
    setValue(row, wanted->value);
    row.callback = wanted->callback;
    row.data = wanted->data;
    row.page = id - 1;
    row.number = page->rows++;
    return row.number;
}

int32_t OL_PC menuItemSet(int32_t id, int32_t number, int32_t value) {
    Row *const row = findPage(id) ? findRow(id - 1, number) : nullptr;
    if (row) {
        setValue(*row, value);
    }
    return row ? 1 : 0;
}

} // namespace

const Page *pageOf(int32_t mod, int32_t index) {
    const ModPage &page = pages[index];
    return mod != noPcMod && page.owner == mod && !page.isLinked ? &page.page : nullptr;
}

void updatePages(int32_t mod) {
    for (Row &row : rows) {
        if (row.page < 0 || pages[row.page].owner != mod || !row.isUsed) {
            continue;
        }
        row.isUsed = false;
        if (row.kind == RowKind::Toggle) {
            row.value = row.on ? 1 : 0;
        }
        if (row.callback) {
            addPcJob(mod, {.work =
                               [](const PcJob &job) {
                                   reinterpret_cast<Callback *>(const_cast<void *>(job.function))(
                                       static_cast<int32_t>(job.values[0]), static_cast<int32_t>(job.values[1]),
                                       static_cast<int32_t>(job.values[2]), reinterpret_cast<void *>(job.values[3]));
                               },
                           .function = reinterpret_cast<const void *>(row.callback),
                           .values = {static_cast<uint64_t>(row.page + 1), static_cast<uint64_t>(row.number),
                                      static_cast<uint64_t>(row.kind == RowKind::Action ? 0 : row.value),
                                      reinterpret_cast<uint64_t>(row.data)}});
        }
    }
}

void removePages(int32_t mod) {
    for (int32_t i = 0; i < mostPages; i++) {
        if (pages[i].owner != mod) {
            continue;
        }
        for (Row &row : rows) {
            if (row.page == i) {
                row = {};
            }
        }
        /* The player may look at it right now. */
        pages[i].page.items = {};
        pages[i].owner = noPcMod;
        pages[i].rows = 0;
        changeList();
    }
}

Functions pageFunctions() {
    static const PcFunction all[] = {
        pcFunction("menuPageAdd", menuPageAdd),
        pcFunction("menuItemAdd", menuItemAdd),
        pcFunction("menuItemSet", menuItemSet),
    };
    return all;
}

} // namespace pcMods
