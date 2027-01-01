#include "core/stock_models.hpp"

#include "core/host.hpp"
#include "ol/custom_models.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

using Kind = ModelBox::Kind;

struct FileForm {
    Kind kind;
    const char *suffix; /* of the name */
    const char *ending;
    streamer::FileKind fileKind;
};

constexpr FileForm forms[] = {
    {.kind = Kind::Car, .suffix = "", .ending = ".pft", .fileKind = streamer::FileKind::Fragment},
    {.kind = Kind::Car, .suffix = "_mid", .ending = ".pft", .fileKind = streamer::FileKind::Fragment},
    {.kind = Kind::Car, .suffix = "_hi", .ending = ".pft", .fileKind = streamer::FileKind::Fragment},
    {.kind = Kind::Clothes, .suffix = "", .ending = ".pdr", .fileKind = streamer::FileKind::Drawable},
    {.kind = Kind::Clothes, .suffix = "+hi", .ending = ".pdd", .fileKind = streamer::FileKind::DrawableSet},
};

constexpr int32_t filesOf(Kind kind) {
    return kind == Kind::Car ? 3 : 2;
}

const FileForm &formOf(Kind kind, int32_t file) {
    return forms[(kind == Kind::Car ? 0 : filesOf(Kind::Car)) + (file % filesOf(kind))];
}

struct Job {
    bool isBusy = false;
    Kind kind = Kind::Car;
    char model[ModelBox::modelSize] = {};
    int32_t file = 0;
    int32_t saved = 0; /* files */
    streamer::StockFile stock;
    bool isOpen = false;
    uint64_t at = 0;
    uint32_t sent = 0; /* bytes that the loader has now */
};

Job job;
char report[128];

ModelBox &box() {
    return host()->shared->models;
}

void say(const char *what) {
    char line[200];
    TextWriter(line).append("models: ", job.model, ": ", what);
    log(line);
}

/* Somebody may only know the hash of a name. The model itself tells its name, and only that leads to its other file. */
void learnName() {
    char name[ModelBox::modelSize];
    const streamer::FileName known = streamer::fileNameOf(job.model);
    if (known.key == 0 && job.stock.readName(name) && streamer::fileNameOf(name).hash == known.hash) {
        say(name);
        copyText(job.model, name);
    }
}

const char *openNext() {
    char name[ModelBox::modelSize + 8];
    stockModels::writeName(name, job.kind, job.model, job.file);
    const streamer::FileKind kind = stockModels::fileKind(job.kind, job.file);
    const uint32_t index = streamer::findFile(kind, streamer::fileNameOf(name));
    if (index == streamer::none || !streamer::isUsable(index)) {
        return "The game has no model with this name";
    }
    say("looking for it in the game's archives");
    if (const char *const wrong = job.stock.open(stockHandleOf(index))) {
        return wrong;
    }
    if (job.kind == Kind::Clothes && job.file == 0) {
        learnName();
    }
    job.isOpen = true;
    job.at = 0;
    return nullptr;
}

void finish() {
    TextWriter(report).append("Saved ", job.saved, job.saved == 1 ? " file of " : " files of ", job.model);
    job = {};
}

void goToNextFile() {
    job.isOpen = false;
    job.file++;
    if (job.file == filesOf(job.kind)) {
        finish();
    }
}

} // namespace

namespace stockModels {

void writeName(List<char> out, ModelBox::Kind kind, const char *model, int32_t file) {
    TextWriter(out.begin(), static_cast<size_t>(out.size())).append(model, formOf(kind, file).suffix);
}

streamer::FileKind fileKind(ModelBox::Kind kind, int32_t file) {
    return formOf(kind, file).fileKind;
}

bool isBusy() {
    return job.isBusy;
}

bool work() {
    constexpr uint32_t magic = 0x38435352; /* RSC8 */
    constexpr uint32_t notPacked = 0x1f00;
    if (!job.isOpen) {
        if (const char *const wrong = openNext()) {
            if (job.file == 0) {
                stop(wrong);
            } else {
                say(wrong);
                goToNextFile(); /* not every model has all of them */
            }
            return false;
        }
    }
    const uint32_t head[] = {magic, notPacked | (job.stock.system() & 0xfU) << 4U | (job.stock.graphics() & 0xfU),
                             job.stock.system(), job.stock.graphics()};
    const uint64_t total = sizeof head + job.stock.size();
    uint32_t used = 0;
    if (job.at == 0) {
        __builtin_memcpy(box().room, head, sizeof head);
        used = sizeof head;
    }
    while (used < ModelBox::roomSize && job.at + used < total) {
        uint64_t size = total - job.at - used;
        size = size < streamer::StockFile::mostAtOnce ? size : streamer::StockFile::mostAtOnce;
        size = size < ModelBox::roomSize - used ? size : ModelBox::roomSize - used;
        if (!job.stock.read(job.at + used - sizeof head, box().room + used, static_cast<uint32_t>(size))) {
            stop("The game's archive can not be read");
            return false;
        }
        used += static_cast<uint32_t>(size);
    }
    char name[ModelBox::modelSize + 8];
    writeName(name, job.kind, job.model, job.file);
    TextWriter(box().name).append(name, formOf(job.kind, job.file).ending);
    box().start = job.at;
    box().total = total;
    box().size = used;
    job.sent = used;
    constexpr uint64_t whole = 100;
    TextWriter(report).append("Saving ", box().name, ": ", (job.at + used) * whole / total, " %");
    return true;
}

void receive(const char *wrong) {
    if (!job.isBusy) {
        return;
    }
    if (wrong) {
        stop(wrong);
        return;
    }
    job.at += job.sent;
    if (job.at == sizeof(uint32_t[4]) + job.stock.size()) {
        job.saved++;
        goToNextFile();
    }
}

void stop(const char *why) {
    if (job.isBusy) {
        say(why);
        copyText(report, why);
        job = {};
    }
}

void reset() {
    job = {};
    report[0] = '\0';
}

} // namespace stockModels

void saveStockModel(CustomModel::Kind kind, const char *model) {
    if (job.isBusy) {
        return;
    }
    job = {.isBusy = true, .kind = static_cast<Kind>(kind)};
    copyText(job.model, model);
    copyText(report, "Looking for it");
}

const char *stockModelReport() {
    return report;
}

bool isSavingStockModel() {
    return job.isBusy;
}

} // namespace ol
