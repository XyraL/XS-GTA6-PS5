#include "scripts/script.hpp"

/* The rows that scripts have on their page: menu.button, menu.toggle and so on. */

using namespace ol;

namespace scripts {

namespace {

constexpr char rowName[] = "row";
constexpr int32_t mostChoices = 24;

struct Row {
    Script *owner = nullptr; /* nullptr for a free one */
    uint32_t number = 0;     /* no other row ever has it */
    ItemKind kind = ItemKind::Section;
    bool isDecimal = false;
    bool isUsed = false; /* by the player, and the script does not know yet */
    char label[64] = {};
    char about[96] = {};
    char text[80] = {}; /* of an info, or the unit of a number */

    bool on = false;
    int32_t number32 = 0;
    IntRange range = {.step = 0}; /* all zeros, so that the free rows take no room in the file */
    float decimal = 0.0F;
    FloatRange decimalRange = {.step = 0.0F};
    int32_t choice = 0;
    char choices[400] = {}; /* the names, one after the other */
    const char *names[mostChoices + 1] = {};

    int function = 0; /* its place, or LUA_NOREF */
};

/* In the order in which they were made. */
constinit Row rows[mostRows];
uint32_t lastNumber;

/* What a script has in its hands. */
struct RowId {
    int32_t index;
    uint32_t number;
};

/* The rows of a script stay in order, so a free one in between is not used while there are others behind it. */
Row *addRow(lua_State *state, ItemKind kind) {
    Script &script = scriptOf(state);
    int32_t used = 0;
    int32_t free = 0;
    for (int32_t i = mostRows - 1; i >= 0; i--) {
        used += rows[i].owner == &script ? 1 : 0;
        free = rows[i].owner && free == 0 ? i + 1 : free;
    }
    if (used >= mostRowsOfScript) {
        luaL_error(state, "a script can have %d rows", int{mostRowsOfScript});
    }
    if (free == mostRows) {
        /* Nothing is left at the end, so the others move together. A script finds its rows by their number. */
        changePages();
        free = 0;
        for (int32_t i = 0; i < mostRows; i++) {
            if (rows[i].owner) {
                if (free != i) {
                    rows[free] = rows[i];
                    rows[i].owner = nullptr;
                }
                free++;
            }
        }
        for (int32_t i = 0; i < free; i++) {
            /* The names of a choice point into the row itself. */
            for (const char *&name : rows[i].names) {
                name = nullptr;
            }
            const char *text = rows[i].choices;
            for (int32_t name = 0; name < mostChoices && *text != '\0'; name++) {
                rows[i].names[name] = text;
                text += textLength(text) + 1;
            }
        }
    }
    if (free == mostRows) {
        luaL_error(state, "all scripts together can have %d rows", int{mostRows});
    }
    Row &row = rows[free];
    row = {};
    row.number = ++lastNumber;
    row.kind = kind;
    row.function = LUA_NOREF;
    copyText(row.label, luaL_checkstring(state, 1));
    return &row;
}

/* The row belongs to the script from here on, as nothing can go wrong any more. */
int finishRow(lua_State *state, Row &row, int function, int about) {
    if (!lua_isnoneornil(state, about)) {
        copyText(row.about, luaL_checkstring(state, about));
    }
    if (!lua_isnoneornil(state, function)) {
        luaL_checktype(state, function, LUA_TFUNCTION);
    }
    auto &id = *static_cast<RowId *>(lua_newuserdatauv(state, sizeof(RowId), 0));
    id = {.index = static_cast<int32_t>(&row - rows), .number = row.number};
    luaL_setmetatable(state, rowName);
    if (!lua_isnoneornil(state, function)) {
        lua_pushvalue(state, function);
        row.function = luaL_ref(state, LUA_REGISTRYINDEX);
    }
    row.owner = &scriptOf(state);
    changePages();
    return 1;
}

/* An error for one that was removed. */
Row &checkRow(lua_State *state) {
    auto &id = *static_cast<RowId *>(luaL_checkudata(state, 1, rowName));
    if (rows[id.index].owner != &scriptOf(state) || rows[id.index].number != id.number) {
        id.index = 0;
        for (int32_t i = 0; i < mostRows; i++) {
            if (rows[i].owner == &scriptOf(state) && rows[i].number == id.number) {
                id.index = i;
            }
        }
    }
    Row &row = rows[id.index];
    luaL_argcheck(state, row.owner == &scriptOf(state) && row.number == id.number, 1, "this row was removed");
    return row;
}

/* --- Making them ------------------------------------------------------------------------------------ */

int setTitle(lua_State *state) {
    copyText(scriptOf(state).title, luaL_checkstring(state, 1));
    changePages();
    return 0;
}

int addSection(lua_State *state) {
    lua_settop(state, 1);
    return finishRow(state, *addRow(state, ItemKind::Section), 2, 3);
}

int addButton(lua_State *state) {
    lua_settop(state, 3);
    luaL_checktype(state, 2, LUA_TFUNCTION);
    return finishRow(state, *addRow(state, ItemKind::Action), 2, 3);
}

int addToggle(lua_State *state) {
    lua_settop(state, 4);
    Row &row = *addRow(state, ItemKind::Toggle);
    row.on = lua_toboolean(state, 2) != 0;
    return finishRow(state, row, 3, 4);
}

lua_Number fieldOr(lua_State *state, int table, const char *name, lua_Number otherwise) {
    lua_getfield(state, table, name);
    int isNumber = 0;
    const lua_Number number = lua_tonumberx(state, -1, &isNumber);
    if (isNumber == 0 && !lua_isnil(state, -1)) {
        luaL_error(state, "\"%s\" has to be a number", name);
    }
    lua_pop(state, 1);
    return isNumber != 0 ? number : otherwise;
}

bool isWhole(lua_Number number) {
    constexpr lua_Number large = 1'000'000'000;
    return number > -large && number < large && number == static_cast<lua_Number>(static_cast<int32_t>(number));
}

/* As many as are needed to show each step. */
int32_t decimalsOf(lua_Number step) {
    constexpr int32_t mostDecimals = 3;
    constexpr lua_Number ten = 10.0;
    constexpr lua_Number nothing = 0.0001;
    int32_t decimals = 0;
    for (; decimals < mostDecimals; decimals++) {
        const lua_Number rest = step - static_cast<lua_Number>(static_cast<int64_t>(step + nothing));
        if (rest < nothing) {
            break;
        }
        step *= ten;
    }
    return decimals;
}

int addNumber(lua_State *state) {
    lua_settop(state, 4);
    luaL_checktype(state, 2, LUA_TTABLE);
    const lua_Number min = fieldOr(state, 2, "min", 0);
    const lua_Number max = fieldOr(state, 2, "max", 100);
    const lua_Number step = fieldOr(state, 2, "step", 1);
    const lua_Number value = clamp(fieldOr(state, 2, "value", min), min, max);
    luaL_argcheck(state, max > min, 2, "\"max\" has to be more than \"min\"");
    luaL_argcheck(state, step > 0, 2, "\"step\" has to be more than 0");
    constexpr lua_Number mostSteps = 1'000'000;
    luaL_argcheck(state, (max - min) / step <= mostSteps, 2, "there are too many steps");
    lua_getfield(state, 2, "unit");
    const char *const unit = luaL_optstring(state, -1, "");

    Row &row = *addRow(state, ItemKind::Number);
    copyText(row.text, unit);
    lua_settop(state, 4);
    row.isDecimal = !isWhole(min) || !isWhole(max) || !isWhole(step) || !isWhole(value);
    if (row.isDecimal) {
        row.kind = ItemKind::Decimal;
        row.decimal = static_cast<float>(value);
        row.decimalRange = {
            .min = static_cast<float>(min),
            .max = static_cast<float>(max),
            .step = static_cast<float>(step),
            .initial = static_cast<float>(value),
            .decimals = decimalsOf(step),
        };
    } else {
        row.number32 = static_cast<int32_t>(value);
        row.range = {
            .min = static_cast<int32_t>(min),
            .max = static_cast<int32_t>(max),
            .step = static_cast<int32_t>(step),
            .initial = static_cast<int32_t>(value),
        };
    }
    return finishRow(state, row, 3, 4);
}

/* Copies the names of a list into the row. */
void takeNames(lua_State *state, Row &row, int index) {
    luaL_checktype(state, index, LUA_TTABLE);
    const auto size = static_cast<int32_t>(clamp<lua_Unsigned>(lua_rawlen(state, index), 0, mostChoices + 1));
    luaL_argcheck(state, size > 0 && size <= mostChoices, index, "a choice needs 1 to 24 names");
    size_t used = 0;
    for (int32_t i = 0; i < size; i++) {
        lua_geti(state, index, i + 1);
        size_t length = 0;
        const char *const name = luaL_tolstring(state, -1, &length);
        if (length == 0 || used + length + 2 > sizeof row.choices) {
            luaL_argerror(state, index, length == 0 ? "a name is empty" : "the names are too long together");
        }
        copyText(row.choices + used, sizeof row.choices - used, name, length);
        row.names[i] = row.choices + used;
        used += textLength(row.choices + used) + 1;
        lua_pop(state, 2);
    }
    row.choices[used] = '\0';
    row.names[size] = nullptr;
}

int addChoice(lua_State *state) {
    lua_settop(state, 4);
    Row &row = *addRow(state, ItemKind::Choice);
    takeNames(state, row, 2);
    return finishRow(state, row, 3, 4);
}

int addInfo(lua_State *state) {
    lua_settop(state, 3);
    Row &row = *addRow(state, ItemKind::Info);
    if (!lua_isnil(state, 2)) {
        copyText(row.text, luaL_tolstring(state, 2, nullptr));
        lua_pop(state, 1);
    }
    return finishRow(state, row, 4, 3);
}

/* --- Using them ------------------------------------------------------------------------------------- */

/* What it is set to, and for a choice also its name. */
int pushValue(lua_State *state, const Row &row) {
    switch (row.kind) {
    case ItemKind::Toggle:
        lua_pushboolean(state, row.on ? 1 : 0);
        return 1;
    case ItemKind::Number:
        lua_pushinteger(state, row.number32);
        return 1;
    case ItemKind::Decimal:
        lua_pushnumber(state, row.decimal);
        return 1;
    case ItemKind::Choice:
        lua_pushinteger(state, row.choice + 1);
        lua_pushstring(state, row.names[row.choice]);
        return 2;
    case ItemKind::Info:
        lua_pushstring(state, row.text);
        return 1;
    default:
        return 0;
    }
}

int getValue(lua_State *state) {
    return pushValue(state, checkRow(state));
}

int setValue(lua_State *state) {
    Row &row = checkRow(state);
    switch (row.kind) {
    case ItemKind::Toggle:
        row.on = lua_toboolean(state, 2) != 0;
        break;
    case ItemKind::Number:
        row.number32 = checkInteger(state, 2, row.range.min, row.range.max);
        break;
    case ItemKind::Decimal:
        row.decimal = checkNumber(state, 2, row.decimalRange.min, row.decimalRange.max);
        break;
    case ItemKind::Choice:
        row.choice = checkInteger(state, 2, 1, Names(row.names).size()) - 1;
        break;
    case ItemKind::Info:
        copyText(row.text, luaL_tolstring(state, 2, nullptr));
        break;
    default:
        return luaL_argerror(state, 1, "this row has no value");
    }
    return 0;
}

int setLabel(lua_State *state) {
    Row &row = checkRow(state);
    copyText(row.label, luaL_checkstring(state, 2));
    return 0;
}

void freeRow(Row &row) {
    row.owner = nullptr;
    row.number = 0;
}

int removeRow(lua_State *state) {
    Row &row = checkRow(state);
    luaL_unref(state, LUA_REGISTRYINDEX, row.function);
    freeRow(row);
    changePages();
    return 0;
}

constexpr luaL_Reg rowMethods[] = {
    {"get", getValue},      {"set", setValue},   {"label", setLabel},
    {"remove", removeRow},  {nullptr, nullptr},
};

constexpr luaL_Reg menuFunctions[] = {
    {"title", setTitle},   {"section", addSection}, {"button", addButton}, {"toggle", addToggle},
    {"number", addNumber}, {"choice", addChoice},   {"info", addInfo},     {nullptr, nullptr},
};

int pushRowValue(lua_State *state, const void *data) {
    return pushValue(state, *static_cast<const Row *>(data));
}

/* The script gets to know it in its next update. */
void use(const Item &item) {
    const auto place = &item.context<Row>() - rows;
    if (place >= 0 && place < mostRows && rows[place].owner) {
        rows[place].isUsed = true;
    }
}

Item itemOf(const Row &constRow) {
    Row &row = rows[&constRow - rows];
    const auto withAbout = [&row](const Item &item) { return row.about[0] != '\0' ? item.about(row.about) : item; };
    switch (row.kind) {
    case ItemKind::Action:
        return withAbout(Action(row.label, use).with(&row));
    case ItemKind::Toggle:
        return withAbout(Toggle(row.label, row.on).onChange(use).with(&row));
    case ItemKind::Number:
        return withAbout(Number(row.label, row.number32, row.range, row.text).onChange(use).with(&row));
    case ItemKind::Decimal:
        return withAbout(Number(row.label, row.decimal, row.decimalRange, row.text).onChange(use).with(&row));
    case ItemKind::Choice:
        return withAbout(Choice(row.label, row.choice, row.names).onChange(use).with(&row));
    case ItemKind::Info:
        return withAbout(Info(row.label, nullptr).showing(row.text));
    default:
        return Section(row.label);
    }
}

} // namespace

void addMenu(lua_State *state) {
    luaL_newmetatable(state, rowName);
    lua_newtable(state);
    luaL_setfuncs(state, rowMethods, 0);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);
    addTable(state, "menu", menuFunctions);
}

void updateRows(Script &script) {
    for (Row &row : rows) {
        if (row.owner == &script && row.isUsed) {
            row.isUsed = false;
            if (row.function != LUA_NOREF) {
                callFunction(script, row.function, pushRowValue, &row);
            }
        }
    }
}

void removeRows(const Script &script) {
    for (Row &row : rows) {
        if (row.owner == &script) {
            freeRow(row);
        }
    }
}

int32_t writeRows(const Script &script, List<Item> out) {
    int32_t written = 0;
    for (const Row &row : rows) {
        if (row.owner == &script && written < out.size()) {
            out[written++] = itemOf(row);
        }
    }
    return written;
}

} // namespace scripts
