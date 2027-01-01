#include "online/looks.hpp"

#include "common/people.hpp"

using namespace ol;

namespace lan {

namespace {

/* Most parts look as usual, and then their id is enough. Before another one there is a 0 and how it looks. */
void writeParts(const PartList &list, xl_look &out) {
    out.count = 0;
    for (const uint64_t piece : list.pieces()) {
        const auto part = static_cast<uint32_t>(piece);
        const auto look = static_cast<uint32_t>(piece >> 32U);
        const bool isUsual = look == PartList::usualLook;
        if (part == 0 || out.count + (isUsual ? 1 : 3) > XL_LOOK) {
            continue;
        }
        if (!isUsual) {
            out.numbers[out.count++] = 0;
            out.numbers[out.count++] = look;
        }
        out.numbers[out.count++] = part;
    }
}

void readParts(const xl_look &look, const PartList &list) {
    uint32_t next = PartList::usualLook;
    for (int32_t i = 0; i < look.count && i < XL_LOOK; i++) {
        if (look.numbers[i] == 0) {
            i++;
            next = i < look.count && i < XL_LOOK ? look.numbers[i] : next;
            continue;
        }
        if (isPart(look.numbers[i])) { /* the other one may have another version of the game */
            list.addPiece((static_cast<uint64_t>(next) << 32U) | look.numbers[i]);
        }
        next = PartList::usualLook;
    }
}

xl_look told;
bool hasTold;

} // namespace

void tellLook(const Player &player) {
    constexpr uint32_t between = 45;
    static xl_look now;
    if (!isTick(between) && hasTold) {
        return;
    }
    __builtin_memset(&now, 0, sizeof now);
    now.model = player.model();
    if (areKnown(needs<partListNeeds>)) {
        const PartList list = PartList::open();
        if (!list) {
            return; /* the next time will do */
        }
        list.copyWorn(player);
        writeParts(list, now);
        list.close();
    }
    if (now.model != 0 && (!hasTold || !sameBytes(&now, &told, sizeof now))) {
        told = now;
        hasTold = true;
        online::setLook(now);
    }
}

void forgetLook() {
    hasTold = false;
}

bool isPerson(uint64_t model) {
    if (model == 0 || !isModelInGame(model)) {
        return false;
    }
    for (const CatalogGroup &group : peopleGroups) {
        for (const CatalogEntry &entry : group.entries) {
            if (entry.id == model) {
                return true;
            }
        }
    }
    return false;
}

uint64_t standInFor(const char *name, uint32_t tries) {
    constexpr uint32_t prime = 16777619;
    uint32_t number = 2166136261U + tries;
    for (; *name != '\0'; name++) {
        number = (number ^ static_cast<uint8_t>(*name)) * prime;
    }
    number ^= number >> 15U;
    const List<const CatalogEntry> all = peopleGroups[peopleGroup::men + static_cast<int32_t>(number & 1U)].entries;
    return all[static_cast<int32_t>((number >> 1U) % static_cast<uint32_t>(all.size()))].id;
}

bool Dresser::start(const Person &person, const xl_look &look) {
    if (isBusy()) {
        return false;
    }
    if (look.count == 0 || !areKnown(needs<partListNeeds, natives::outfitLoaded, natives::pedWear>)) {
        return true; /* they keep what they wear */
    }
    list_ = PartList::open();
    if (!list_) {
        return false;
    }
    readParts(look, list_);
    outfit_ = list_.startLoading();
    person_ = person;
    since_ = tickNumber();
    if (!outfit_) {
        stop();
    }
    return true;
}

void Dresser::update() {
    constexpr uint32_t patience = 300;
    if (!isBusy()) {
        return;
    }
    const bool isReady = outfit_.isLoaded();
    if (isReady && person_ && person_.isAlive()) {
        person_.wear(outfit_);
    }
    if (isReady || tickNumber() - since_ > patience) {
        stop();
    }
}

void Dresser::stop() {
    if (list_) {
        list_.close();
    }
    *this = {};
}

} // namespace lan
