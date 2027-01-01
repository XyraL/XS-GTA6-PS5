#include "check.hpp"
#include "fake_wardrobe.hpp"
#include "game.hpp"

#include "ol/clothes_print.hpp"
#include "ol/ol.hpp"

#include <array>
#include <cstring>
#include <vector>

using namespace ol;

namespace {

constexpr uint64_t pictureOfModel = 0xd2288f458ac8c7e2;
constexpr uint32_t trueColours = 0xfcef23e3;

struct State {
    uint32_t id;
    uint32_t unknown;
    uint64_t model;
    uint64_t picture;
    uint8_t rest[0xa0];
};

static_assert(sizeof(State) == 0xb8);

struct Card {
    uint32_t id;
    uint32_t parent;
    uint32_t room;
    uint32_t count;
    const State *states;
    ClothesSlot slot;
    uint32_t palette;
    uint8_t tints[4];
    uint32_t fabric;
    uint8_t unknown[0x30];
};

static_assert(sizeof(Card) == 0x58);

enum Id : uint32_t { Shirt = 100, ShirtRed, Hoodie, Ring };

/* A shirt in two colours, which share a model, a hoodie, and a ring without anything. */
struct Shop {
    test::FakeWardrobe wardrobe;
    std::array<State, 2> shirt = {{{.id = 1, .model = 0x1111, .picture = 0xa1}, {.id = 2, .picture = 0xa2}}};
    std::array<State, 1> red = {{{.id = 1, .picture = 0xb1}}};
    std::array<State, 1> hoodie = {{{.id = 1, .model = 0x2222, .picture = 0xc1}}};

    Shop() {
        for (const Id id : {Shirt, ShirtRed, Hoodie, Ring}) {
            wardrobe.add(id, id == Ring ? ClothesSlot::Rings : ClothesSlot::TShirts);
        }
        fill(Shirt, 0, shirt.data(), 2);
        fill(ShirtRed, Shirt, red.data(), 1);
        fill(Hoodie, 0, hoodie.data(), 1, 0x88);
    }

    void fill(Id id, uint32_t parent, const State *states, uint32_t count, uint32_t palette = 0x77) {
        Card filled = card(id);
        filled.parent = parent;
        filled.room = count;
        filled.count = count;
        filled.states = states;
        filled.palette = palette;
        filled.tints[0] = 9;
        filled.fabric = 5;
        std::memcpy(wardrobe.cardOf(id), &filled, sizeof filled);
    }

    [[nodiscard]] Card card(Id id) {
        Card card = {};
        std::memcpy(&card, wardrobe.cardOf(id), sizeof card);
        return card;
    }
};

ClothesPiece piece(Id id) {
    return {.id = id, .slot = ClothesSlot::TShirts};
}

} // namespace

TEST(aPieceShowsThePictureOfAnother) {
    test::start();
    Shop shop;
    CHECK(!hasOtherPrint(piece(Shirt)));
    CHECK(takePrint(piece(Shirt), piece(Hoodie)));
    CHECK(hasOtherPrint(piece(Shirt)));
    const Card card = shop.card(Shirt);
    CHECK_EQUAL(card.count, 2U);
    CHECK_EQUAL(card.states[0].picture, 0xc1U);
    CHECK_EQUAL(card.states[1].picture, 0xc1U);
    CHECK_EQUAL(card.states[0].model, 0x1111U); /* the same model as before */
    CHECK_EQUAL(card.palette, 0x88U);           /* the picture may only be a pattern for its colours */
    CHECK_EQUAL(shop.shirt[0].picture, 0xa1U);  /* the game's own stay as they are */

    CHECK(resetPrint(piece(Shirt)));
    CHECK(!hasOtherPrint(piece(Shirt)));
    CHECK(shop.card(Shirt).states == shop.shirt.data());
    CHECK_EQUAL(shop.card(Shirt).palette, 0x77U);
    CHECK_EQUAL(shop.card(Shirt).tints[0], 9);
    CHECK_EQUAL(shop.card(Shirt).fabric, 5U);
}

TEST(aCardThatIsAnotherOneByNowStaysAsItIs) {
    test::start();
    Shop shop;
    CHECK(takePrint(piece(Shirt), piece(Hoodie)));
    CHECK(hasOtherPrint(piece(Shirt)));
    shop.fill(Shirt, 0, shop.red.data(), 1); /* the game read its table again */
    CHECK(!hasOtherPrint(piece(Shirt)));
    CHECK(!resetPrint(piece(Shirt)));
    CHECK(!takePrint(piece(Shirt), piece(Hoodie)));
    CHECK(shop.card(Shirt).states == shop.red.data());
    CHECK_EQUAL(shop.card(Shirt).palette, 0x77U);
}

TEST(coloursCanComeFromTheParent) {
    test::start();
    Shop shop;
    shop.fill(ShirtRed, Shirt, shop.red.data(), 1, 0);
    CHECK(takePrint(piece(Hoodie), piece(ShirtRed)));
    CHECK_EQUAL(shop.card(Hoodie).states[0].picture, 0xb1U);
    CHECK_EQUAL(shop.card(Hoodie).palette, 0x77U);
}

TEST(swappedPiecesKeepTheirOwnPictures) {
    test::start();
    Shop shop;
    CHECK(takePrint(piece(Shirt), piece(Hoodie)));
    CHECK(takePrint(piece(Hoodie), piece(Shirt))); /* the one that it had at first */
    CHECK_EQUAL(shop.card(Hoodie).states[0].picture, 0xa1U);
    CHECK_EQUAL(shop.card(Shirt).states[0].picture, 0xc1U);
}

TEST(aPieceOfTheUserShowsItsOwnPicture) {
    test::start();
    Shop shop;
    CHECK(useModelsPrint(piece(ShirtRed)));
    CHECK_EQUAL(shop.card(ShirtRed).states[0].picture, pictureOfModel);
    CHECK_EQUAL(shop.card(ShirtRed).palette, trueColours);
    CHECK_EQUAL(shop.card(ShirtRed).tints[0], 0);
    CHECK_EQUAL(shop.card(ShirtRed).fabric, 0U);
    CHECK_EQUAL(modelOf(piece(ShirtRed)), 0x1111U); /* that of its parent */
    CHECK_EQUAL(modelOf(piece(Hoodie)), 0x2222U);
}

TEST(piecesThatCanNotBeChanged) {
    test::start();
    Shop shop;
    CHECK(!takePrint(piece(Ring), piece(Hoodie)));
    CHECK(!takePrint(piece(Shirt), piece(Ring)));
    CHECK(!takePrint({}, piece(Shirt)));
    CHECK(!takePrint(piece(Shirt), {}));
    CHECK(!useModelsPrint({.id = 999}));
    CHECK(!resetPrint(piece(Shirt)));
    CHECK_EQUAL(modelOf(piece(Ring)), 0U);

    shop.fill(Shirt, 0, shop.shirt.data(), 5000); /* nonsense */
    CHECK(!useModelsPrint(piece(Shirt)));
    shop.fill(Shirt, Shirt, shop.shirt.data(), 0); /* its own parent */
    CHECK_EQUAL(modelOf(piece(Shirt)), 0U);
    test::remove(addresses::outfitPieceFind);
    CHECK(!useModelsPrint(piece(Hoodie)));
}

TEST(onlySoManyPiecesCanChange) {
    test::start();
    Shop shop;
    std::vector<uint32_t> ids;
    for (uint32_t id = 1000; id < 1040; id++) {
        ids.push_back(id);
        shop.wardrobe.add(id, ClothesSlot::TShirts);
    }
    int32_t changed = 0;
    for (const uint32_t id : ids) {
        shop.fill(static_cast<Id>(id), 0, shop.hoodie.data(), 1);
        changed += useModelsPrint({.id = id}) ? 1 : 0;
    }
    CHECK_EQUAL(changed, 24);
    CHECK(useModelsPrint({.id = ids[0]})); /* one of them again */
}
