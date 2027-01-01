#include "ol_loader/model_mesh.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace ol::loader {

namespace {

struct CloseFile {
    void operator()(FILE *file) const { std::fclose(file); }
};

/* A file has two parts: first the tables, then the vertices and triangles. An address says with its first digit in
 * which of them it is. */
class CarFile {
  public:
    explicit CarFile(const std::string &path) : file_(std::fopen(path.c_str(), "rb")) {
        uint32_t head[4] = {};
        if (!file_ || std::fread(head, 1, sizeof head, file_.get()) != sizeof head) {
            return;
        }
        constexpr uint32_t largest = 64U << 20U;
        const uint32_t size = head[2] & 0x7ffffff0U;
        if (size > largest) {
            return;
        }
        tables_.resize(size);
        if (std::fread(tables_.data(), 1, size, file_.get()) != size) {
            tables_.clear();
        }
        meshSize_ = head[3] & 0xfffffff0U;
    }

    template <typename T> [[nodiscard]] std::optional<T> read(uint64_t place) const {
        if (place > tables_.size() || tables_.size() - place < sizeof(T)) {
            return std::nullopt;
        }
        T value;
        std::memcpy(&value, tables_.data() + place, sizeof value);
        return value;
    }

    /* Where the address at this place leads to in the tables. */
    [[nodiscard]] std::optional<uint64_t> follow(uint64_t place) const { return addressIn(place, tablePart); }

    /* The words that the address at this place leads to in the second part. */
    [[nodiscard]] bool readWords(uint64_t place, uint32_t count, std::vector<uint32_t> &words) const {
        const std::optional<uint64_t> start = addressIn(place, meshPart);
        const uint64_t size = uint64_t{count} * sizeof(uint32_t);
        if (!start || *start > meshSize_ || meshSize_ - *start < size) {
            return false;
        }
        words.resize(count);
        return std::fseek(file_.get(), static_cast<long>(headSize + tables_.size() + *start), SEEK_SET) == 0 &&
               std::fread(words.data(), 1, size, file_.get()) == size;
    }

  private:
    static constexpr uint64_t headSize = 16;
    static constexpr uint64_t tablePart = 5;
    static constexpr uint64_t meshPart = 6;
    static constexpr uint32_t partShift = 28;

    [[nodiscard]] std::optional<uint64_t> addressIn(uint64_t place, uint64_t part) const {
        const std::optional<uint64_t> address = read<uint64_t>(place);
        if (!address || *address >> partShift != part) {
            return std::nullopt;
        }
        return *address & ((uint64_t{1} << partShift) - 1);
    }

    std::unique_ptr<FILE, CloseFile> file_;
    std::vector<uint8_t> tables_;
    uint64_t meshSize_ = 0;
};

/* The console only keeps the newest vertices of a piece at hand. So each new one has to be the next in the list, and a
 * triangle can not go back far. Models for the PC do not care about that. */
bool canBeDrawn(std::span<const uint32_t> triangles) {
    constexpr int32_t mostBack = 32;
    constexpr uint32_t shifts[] = {0, 7, 14};
    int32_t newest = -1;
    for (const uint32_t word : triangles) {
        int32_t lowest = std::numeric_limits<int32_t>::max();
        for (const uint32_t shift : shifts) {
            const auto corner = static_cast<int32_t>((word >> shift) & 0x7fU);
            if (corner > newest + 1) {
                return false;
            }
            newest = std::max(newest, corner);
            lowest = std::min(lowest, corner);
        }
        if (newest - lowest > mostBack) {
            return false;
        }
    }
    return true;
}

/* Three words, four for each piece, then the triangles of all pieces. Returns false when that does not add up. */
bool addPieces(std::span<const uint32_t> words, MeshReport &report) {
    constexpr size_t headWords = 3;
    constexpr size_t pieceWords = 4;
    if (words.size() < headWords) {
        return false;
    }
    const size_t pieces = words[0] & 0xffffU;
    const size_t triangles = words[1];
    size_t next = headWords + (pieces * pieceWords);
    if (next > words.size() || triangles > words.size() - next) {
        return false;
    }
    const size_t end = next + triangles;
    for (size_t i = 0; i < pieces; i++) {
        const size_t size = ((words[headWords + (i * pieceWords)] >> 7U) & 0x7fU) + 1;
        if (size > end - next) {
            return false;
        }
        report.pieces++;
        report.wrong += canBeDrawn(words.subspan(next, size)) ? 0 : 1;
        next += size;
    }
    return next == end;
}

/* One part of the car with one material. */
bool addGeometry(const CarFile &file, uint64_t geometry, MeshReport &report) {
    const std::optional<uint64_t> record = file.follow(geometry + 0x40);
    const std::optional<uint64_t> buffer = record ? file.follow(*record) : std::nullopt;
    const std::optional<uint32_t> count = buffer ? file.read<uint32_t>(*buffer + 8) : std::nullopt;
    std::vector<uint32_t> words;
    return count && file.readWords(*buffer + 0x18, *count, words) && addPieces(words, report);
}

/* Calls `visit` with each entry of a list of addresses, until it returns false. */
template <typename Visit> bool visitList(const CarFile &file, uint64_t start, uint64_t size, Visit visit) {
    const std::optional<uint64_t> list = file.follow(start);
    const std::optional<uint16_t> count = file.read<uint16_t>(size);
    if (!list || !count) {
        return false;
    }
    for (uint64_t i = 0; i < *count; i++) {
        const std::optional<uint64_t> entry = file.follow(*list + (i * sizeof(uint64_t)));
        if (!entry || !visit(*entry)) {
            return false;
        }
    }
    return true;
}

} // namespace

MeshReport lookAtMesh(const std::string &path) {
    constexpr uint64_t distances = 4;
    constexpr int32_t mostGeometries = 4096; /* a car of the game has about a hundred */
    const CarFile file(path);
    MeshReport report;
    int32_t geometries = 0;
    const std::optional<uint64_t> drawable = file.follow(0x18);
    if (!drawable) {
        return report;
    }
    for (uint64_t i = 0; i < distances; i++) {
        const uint64_t place = *drawable + 0x50 + (i * sizeof(uint64_t));
        if (file.read<uint64_t>(place).value_or(1) == 0) {
            continue; /* not every distance has a model */
        }
        const std::optional<uint64_t> models = file.follow(place);
        const bool isWhole = models && visitList(file, *models, *models + 8, [&](uint64_t model) {
                                 return visitList(file, model + 8, model + 0x10, [&](uint64_t geometry) {
                                     return ++geometries <= mostGeometries && addGeometry(file, geometry, report);
                                 });
                             });
        if (!isWhole) {
            return report;
        }
    }
    report.isKnown = geometries > 0;
    return report;
}

} // namespace ol::loader
