#include "ol/clothes_print.hpp"

#include "core/clothes_print.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

/* One way a piece can look. */
struct State {
    uint32_t id;
    uint32_t unknown1;
    uint64_t model; /* 0 for that of the parent */
    uint64_t picture;
    uint64_t relief;
    uint64_t material;
    uint8_t unknown2[0x90];
};

/* What the game knows about a piece. */
struct Card {
    uint32_t id;
    uint32_t parent;
    uint32_t stateRoom;
    uint32_t stateCount;
    uintptr_t states;
    ClothesSlot slot;
    uint32_t palette;
    uint8_t tints[4];
    uint32_t fabric;
    uint8_t unknown[0x30];
};

static_assert(sizeof(State) == 0xb8, "the table of clothes must match the game");
static_assert(sizeof(Card) == 0x58, "the table of clothes must match the game");
static_assert(offsetof(Card, palette) == 0x1c, "the table of clothes must match the game");

constexpr uint32_t trueColours = 0xfcef23e3; /* a palette that leaves a picture as it is */
constexpr uint64_t pictureOfModel = 0xd2288f458ac8c7e2;
constexpr uint32_t mostStates = 64; /* of one piece */
constexpr int32_t mostChanged = 24; /* pieces */
constexpr int32_t stateRoom = 512;  /* of all of them */
constexpr int32_t mostParents = 8;

/* The game reads the states of these from here, so what is used stays used. */
struct Changed {
    uintptr_t place;
    Card before;
    int32_t firstState;
};

Changed changed[mostChanged];
int32_t changedCount;
State states[stateRoom];
int32_t stateCount;

uintptr_t placeOf(uint32_t piece) {
    auto *const find = addresses::outfitPieceFind.function<uintptr_t(uintptr_t table, uint32_t id)>();
    return find && piece != 0 ? find(addresses::outfitPieces.get(), piece) : 0;
}

Changed *findChanged(uint32_t piece) {
    for (int32_t i = 0; i < changedCount; i++) {
        if (changed[i].before.id == piece) {
            return &changed[i];
        }
    }
    return nullptr;
}

/* As it is without changes. Without an id when it can not be used. */
Card cardOf(uint32_t piece) {
    if (const Changed *const known = findChanged(piece)) {
        return known->before;
    }
    const uintptr_t place = placeOf(piece);
    const auto card = memory::read<Card>(place);
    const bool isGood = card.id == piece && piece != 0 && card.stateCount > 0 && card.stateCount <= mostStates &&
                        card.stateRoom >= card.stateCount &&
                        memory::isMapped(card.states, card.stateCount * sizeof(State));
    return isGood ? card : Card{};
}

State stateOf(const Card &card, uint32_t index) {
    return memory::read<State>(card.states + (index * sizeof(State)));
}

/* A piece without one of its own has what its parent has. */
template <typename Read> uint64_t findInFamily(uint32_t piece, Read read) {
    for (int32_t i = 0; i < mostParents && piece != 0; i++) {
        const Card card = cardOf(piece);
        for (uint32_t state = 0; state < card.stateCount; state++) {
            if (const uint64_t found = read(stateOf(card, state))) {
                return found;
            }
        }
        const uint32_t parent = card.id != 0 ? card.parent : memory::read<Card>(placeOf(piece)).parent;
        piece = parent == piece ? 0 : parent;
    }
    return 0;
}

/* Whether the card is still where it was, with the states that it had or those from here. */
bool isStillThere(const Changed &change) {
    const auto now = memory::read<Card>(change.place);
    return placeOf(change.before.id) == change.place && now.id == change.before.id &&
           now.stateCount == change.before.stateCount &&
           (now.states == change.before.states ||
            now.states == reinterpret_cast<uintptr_t>(&states[change.firstState]));
}

/* The pointer goes last, so that the game never sees half of it. */
bool write(const Changed &change, const Card &card) {
    return isStillThere(change) && memory::isMapped(change.place, sizeof card, memory::MemoryUse::Write) &&
           memory::write<uint32_t>(change.place + offsetof(Card, palette), card.palette) &&
           memory::writeBytes(change.place + offsetof(Card, tints), card.tints, sizeof card.tints) &&
           memory::write<uint32_t>(change.place + offsetof(Card, fabric), card.fabric) &&
           memory::write<uintptr_t>(change.place + offsetof(Card, states), card.states);
}

Changed *change(uint32_t piece) {
    if (Changed *const known = findChanged(piece)) {
        return known;
    }
    const Card card = cardOf(piece);
    const uintptr_t place = placeOf(piece);
    if (card.id == 0 || changedCount == mostChanged || stateCount + static_cast<int32_t>(card.stateCount) > stateRoom ||
        !memory::isMapped(place, sizeof card, memory::MemoryUse::Write)) {
        return nullptr;
    }
    Changed &added = changed[changedCount++];
    added = {.place = place, .before = card, .firstState = stateCount};
    stateCount += static_cast<int32_t>(card.stateCount);
    return &added;
}

/* How a picture is coloured. */
struct Colours {
    uint32_t palette = trueColours;
    uint8_t tints[4] = {};
    uint32_t fabric = 0;
};

/* Those of the nearest in the family that has any, as the picture may only be a pattern for them. */
Colours coloursOf(uint32_t piece) {
    for (int32_t i = 0; i < mostParents && piece != 0; i++) {
        const Changed *const known = findChanged(piece);
        const Card card = known ? known->before : memory::read<Card>(placeOf(piece));
        if (card.palette != 0) {
            Colours colours = {.palette = card.palette, .fabric = card.fabric};
            __builtin_memcpy(colours.tints, card.tints, sizeof colours.tints);
            return colours;
        }
        piece = card.parent == piece ? 0 : card.parent;
    }
    return {};
}

bool show(uint32_t piece, uint64_t picture, const Colours &colours) {
    const Changed *const change = ol::change(piece);
    if (!change) {
        return false;
    }
    char line[120];
    TextWriter(line).append("clothes: piece ", Hex{piece}, " shows picture ", Hex{picture});
    log(line);
    State *const own = &states[change->firstState];
    for (uint32_t i = 0; i < change->before.stateCount; i++) {
        own[i] = stateOf(change->before, i);
        own[i].picture = picture;
    }
    Card card = change->before;
    card.states = reinterpret_cast<uintptr_t>(own);
    card.palette = colours.palette;
    __builtin_memcpy(card.tints, colours.tints, sizeof card.tints);
    card.fabric = colours.fabric;
    return write(*change, card);
}

} // namespace

bool takePrint(const ClothesPiece &piece, const ClothesPiece &from) {
    const uint64_t picture = findInFamily(from.id, [](const State &state) { return state.picture; });
    return picture != 0 && show(piece.id, picture, coloursOf(from.id));
}

bool useModelsPrint(const ClothesPiece &piece) {
    return show(piece.id, pictureOfModel, {});
}

bool resetPrint(const ClothesPiece &piece) {
    const Changed *const known = findChanged(piece.id);
    return known && write(*known, known->before);
}

bool hasOtherPrint(const ClothesPiece &piece) {
    const Changed *const known = findChanged(piece.id);
    return known && isStillThere(*known) && memory::read<Card>(known->place).states != known->before.states;
}

uint64_t modelOf(const ClothesPiece &piece) {
    return findInFamily(piece.id, [](const State &state) { return state.model; });
}

void resetClothesPrints() {
    changedCount = 0;
    stateCount = 0;
}

} // namespace ol
