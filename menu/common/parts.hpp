#pragma once

#include "common/fixed_list.hpp"

/* Clothes and parts of the body. The game wears both the same way: as a list of parts, each from its own group. */

/* The parts of a group, in the game's own order. */
using PartGroup = FixedList<uint32_t, 32>;

/* Fills several groups at once, given by their ids. */
void readPartGroups(ol::List<const uint32_t> ids, PartGroup *groups);

/* What the game says about a part under this name, or 0. */
uint32_t partProperty(uint32_t part, uint32_t name);

/* Whether the game has it. */
bool isPart(uint32_t part);

/* A list of parts to put on. The game has room for few of them, so each one has to be closed. */
class PartList {
  public:
    static constexpr int32_t most = 255;
    using Parts = FixedList<uint32_t, most>;

    /* A part in its lower half, and how it looks in the upper one. */
    using Pieces = FixedList<uint64_t, most>;
    static constexpr uint32_t usualLook = 0x44e21c90;

    constexpr PartList() = default;

    /* Returns an empty one when the game has no room. */
    static PartList open();
    void close() const;

    explicit operator bool() const;

    /* Everything somebody wears, or only what belongs to their body. */
    void copyWorn(const ol::Person &person) const;
    bool copyBody(const ol::Person &person) const;

    [[nodiscard]] Parts parts() const;
    [[nodiscard]] Pieces pieces() const;
    void add(uint32_t part) const { addPiece((static_cast<uint64_t>(usualLook) << 32U) | part); }
    void addPiece(uint64_t piece) const;
    void remove(uint32_t part) const;

    /* Loads the parts, to be worn as an outfit. The list has to stay open until then. Returns an empty outfit when it
     * did not work. */
    [[nodiscard]] ol::Outfit startLoading() const;

    /* Makes this the body the player's character has in the story, which is saved with the game. */
    void saveAsBody() const;

  private:
    static constexpr uint32_t none = 0xffff;

    explicit constexpr PartList(uint32_t number) : number_(number) {}

    /* Where the game keeps it. */
    [[nodiscard]] uintptr_t data() const;

    uint32_t number_ = none;
};

inline constexpr auto partListNeeds =
    ol::listOf<menu::addresses::parts, menu::addresses::partFind, menu::addresses::partLists,
               menu::addresses::partListLoad, menu::natives::partListOpen, menu::natives::partListClose,
               menu::natives::partListCopyWorn, menu::natives::partListCopyBody, menu::natives::partListAdd,
               menu::natives::partListRemove, menu::natives::characterSaveParts, menu::natives::playerNumber,
               menu::natives::playerCharacter>;
