#include "self/custom_clothes.hpp"

#include "common/model_rows.hpp"
#include "self/dresser.hpp"
#include "self/wardrobe.hpp"

using namespace ol;

namespace {

/* --- What the player wears ------------------------------------------------------------------- */

void writePieceName(TextWriter &out, const ClothesPiece &piece) {
    const char *const name = nameOf(piece);
    const char *const colour = colourOf(piece);
    if (!name) {
        out.append("Without a name ", Hex{piece.id});
        return;
    }
    out.append(name);
    if (colour && colour[0] != '\0') {
        out.append(", ", colour);
    }
}

/* The garments, to pick one of them. */
class Worn {
  public:
    void look() {
        static ClothesPiece room[mostClothesOnPerson];
        const ClothesPiece before = chosen();
        pieces_.clear();
        for (const ClothesPiece &piece : Dresser::clothes().garments(room)) {
            if (!pieces_.add(piece)) {
                break;
            }
        }
        chosen_ = 0;
        for (int32_t i = 0; i < pieces_.size(); i++) {
            TextWriter name(texts_[i]);
            writePieceName(name, pieces_[i]);
            names_[i] = texts_[i];
            chosen_ = pieces_[i] == before ? i : chosen_;
        }
        names_[pieces_.size()] = nullptr;
        if (pieces_.isEmpty()) {
            names_[0] = "Nothing";
            names_[1] = nullptr;
        }
    }

    [[nodiscard]] ClothesPiece chosen() const { return chosen_ < pieces_.size() ? pieces_[chosen_] : ClothesPiece{}; }
    [[nodiscard]] int32_t &number() { return chosen_; }
    [[nodiscard]] Names names() const { return names_; }

  private:
    static constexpr int32_t most = 24;

    FixedList<ClothesPiece, most> pieces_;
    char texts_[most][80] = {};
    const char *names_[most + 1] = {"Nothing", nullptr};
    int32_t chosen_ = 0;
};

Worn worn;

/* --- Putting a piece on again ------------------------------------------------------------------ */

/* The game only looks at the picture of a piece when somebody puts it on. */
class Redresser {
  public:
    void start(const ClothesPiece &piece) {
        piece_ = piece;
        changes_ = dresser.changes();
        since_ = tickNumber();
        dresser.takeOff(piece.slot);
    }

    void frame() {
        constexpr uint32_t patience = 300; /* ticks */
        if (!piece_ || (dresser.changes() != changes_ && Clothes::isChanging())) {
            return;
        }
        if (dresser.changes() != changes_ && Dresser::clothes().pieceIn(piece_.slot) != piece_) {
            dresser.undo(); /* all that was there, in case something took its place */
            allowNewOutfit();
            piece_ = {};
        } else if (tickNumber() - since_ > patience) {
            showHelp("Take it off and put it on again to see it.");
            piece_ = {};
        }
    }

    [[nodiscard]] bool isBusy() const { return static_cast<bool>(piece_); }

  private:
    ClothesPiece piece_;
    uint32_t changes_ = 0;
    uint32_t since_ = 0;
};

Redresser redresser;

/* --- Prints -------------------------------------------------------------------------------------- */

ClothesPiece copied;
char copiedName[80];

void copyPrint() {
    copied = worn.chosen();
    if (copied) {
        TextWriter name(copiedName);
        writePieceName(name, copied);
    }
}

/* `change` returns false when the piece can not have another picture. */
template <typename Change> void changePrint(Change change) {
    const ClothesPiece piece = worn.chosen();
    if (!piece || redresser.isBusy()) {
        showHelp(piece ? "One at a time. It is not done yet." : "You wear nothing that can be changed.");
    } else if (change(piece)) {
        redresser.start(piece);
    } else {
        showHelp("This does not work with this piece.");
    }
}

void putPrintOn() {
    if (!copied) {
        showHelp("Copy the print of another piece first.");
        return;
    }
    changePrint([](const ClothesPiece &piece) { return takePrint(piece, copied); });
}

/* The model of a piece has a name that the game does not tell, only its hash. */
bool writeModelOf(TextWriter &out, const ClothesPiece &piece) {
    constexpr uint32_t digits = 16;
    constexpr uint32_t bits = 4; /* of one digit */
    const uint64_t model = piece ? modelOf(piece) : 0;
    if (model == 0) {
        return false;
    }
    out.append("0x");
    for (uint32_t i = digits; i > 0; i--) {
        out.append("0123456789abcdef"[(model >> ((i - 1) * bits)) & 0xfU]);
    }
    return true;
}

void writeFileName(TextWriter &out) {
    out.append(writeModelOf(out, worn.chosen()) ? ".pdr" : "not known");
}

void saveModel() {
    char name[24];
    TextWriter out(name);
    if (isSavingStockModel()) {
        showHelp("One at a time. It is not done yet.");
    } else if (!writeModelOf(out, worn.chosen())) {
        showHelp("This piece has no model of its own.");
    } else {
        saveStockModel(CustomModel::Kind::Clothes, name);
        showHelp("Saving it. Last saved shows how far it is.");
    }
}

/* --- The page ------------------------------------------------------------------------------------- */

constexpr const OffsetId *clothesNeeds = needs<printNeeds>;

ModelRows models(CustomModel::Kind::Clothes);
FixedList<Item, ModelRows::most + 24> rows;
int32_t resultRow;
int32_t savedRow;

void writeRows() {
    rows.clear();
    rows.add(Section("Swap a print"));
    rows.add(Choice("Piece", worn.number(), worn.names()).needs(clothesNeeds).about("One of the pieces that you wear"));
    rows.add(
        Action("Copy its print", copyPrint).needs(clothesNeeds).about("Then put on another piece, and put it there"));
    rows.add(Info("Copied", nullptr).showing(copiedName));
    rows.add(Action("Put the copied print on it", putPrintOn)
                 .needs(clothesNeeds)
                 .about("For everybody who wears it, until the game closes. Looks best between alike pieces"));
    rows.add(Action("Use the picture in its model", [] { changePrint(useModelsPrint); })
                 .needs(clothesNeeds)
                 .about("Only for a piece of your own that has a picture in its file"));
    rows.add(Action("Give it its own print back", [] { changePrint(resetPrint); }).needs(clothesNeeds));
    rows.add(Section("My clothes"));
    if (!canHaveModels()) {
        rows.add(modelItems::notPossible);
    }
    models.addTo(rows);
    if (models.isEmpty()) {
        rows.add(
            Info("No clothes yet", nullptr).about("Put a .pdr file, and its +hi.pdd if there is one, into the folder"));
    }
    rows.add(Info("File for this piece", writeFileName).about("What the file of its model can be called"));
    rows.add(Action("Save its model's files", saveModel).needs(clothesNeeds).about("To make your own from them"));
    savedRow = rows.size();
    rows.add(modelItems::saved());
    rows.add(Section("More"));
    rows.add(modelItems::lookAgain());
    rows.add(modelItems::onlyCheck());
    resultRow = rows.size();
    rows.add(modelItems::result());
    rows.add(Info("Folder", nullptr).showing(ol::files::clothes).about("Send clothes there with FTP"));
    customClothesPage.items = rows;
}

bool isShown() {
    const Item *const selected = selectedItem();
    return selected && selected >= rows.begin() && selected < rows.end();
}

void frame() {
    constexpr uint32_t framesBetween = 5;
    redresser.frame();
    if (!isTick(framesBetween) || !isShown()) {
        return;
    }
    if (models.isOld()) {
        writeRows();
        return;
    }
    models.refresh(rows);
    rows[resultRow] = modelItems::result();
    rows[savedRow] = modelItems::saved();
}

} // namespace

Page customClothesPage = {
    .title = "Custom Clothes",
    .opened =
        [](const Page & /*page*/) {
            worn.look();
            if (!copied) {
                copyText(copiedName, "Nothing yet");
            }
            writeRows();
            lookForCustomModels();
        },
};

const Feature customClothesFeature = {.init = [] { customClothesPage.items = {}; }, .frame = frame};
