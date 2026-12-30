#include "core/pc_mods.hpp"
#include "ol/text.hpp"

/* The files of Windows programs, as Microsoft describes them ("PE Format"). A file comes from anywhere, so nothing in
 * it is believed without a look at its size. */

namespace ol::pc {

namespace {

struct __attribute__((packed)) FileHeader {
    uint32_t signature; /* "PE" */
    uint16_t machine;
    uint16_t sectionCount;
    uint32_t unknown1[3];
    uint16_t optionalSize;
    uint16_t flags;
};

struct __attribute__((packed)) OptionalHeader {
    uint16_t kind;
    uint16_t unknown1;
    uint32_t unknown2[3];
    uint32_t entry;
    uint32_t unknown3;
    uint64_t base;
    uint32_t unknown4[6];
    uint32_t imageSize;
    uint32_t headerSize;
    uint32_t unknown5[11];
    uint32_t directoryCount;
};
static_assert(offsetof(OptionalHeader, imageSize) == 0x38, "it must be as in the file");
static_assert(sizeof(OptionalHeader) == 0x70, "it must be as in the file");

struct __attribute__((packed)) Section {
    char name[8];
    uint32_t size;
    uint32_t place;
    uint32_t fileSize;
    uint32_t filePlace;
    uint32_t unknown[3];
    uint32_t flags;

    static constexpr uint32_t isCode = 0x20000000; /* it can run */
};
static_assert(sizeof(Section) == 0x28, "it must be as in the file");

struct __attribute__((packed)) ImportedLibrary {
    uint32_t names;
    uint32_t unknown[2];
    uint32_t library;
    uint32_t addresses;
};

struct __attribute__((packed)) Exports {
    uint32_t unknown[5];
    uint32_t functionCount;
    uint32_t nameCount;
    uint32_t functions;
    uint32_t names;
    uint32_t numbers;
};

/* A number that may be at any place. */
template <typename T> struct __attribute__((packed)) Loose {
    T value;
};

constexpr uint32_t mostImage = 0x1000000;

template <typename T> const T *partOf(List<const uint8_t> file, uint64_t place, uint64_t count = 1) {
    const auto size = static_cast<uint64_t>(file.size());
    const bool isInside = place <= size && count * sizeof(T) <= size - place;
    return isInside ? reinterpret_cast<const T *>(file.begin() + place) : nullptr;
}

struct Headers {
    const FileHeader *file = nullptr;
    const OptionalHeader *optional = nullptr;
    const Directory *directories = nullptr;
    const Section *sections = nullptr;
    uint32_t place = 0; /* of the sections */
};

const char *readHeaders(List<const uint8_t> file, Headers &headers) {
    constexpr uint16_t startOfProgram = 0x5a4d;
    constexpr uint32_t signature = 0x4550;
    constexpr uint64_t placeOfHeader = 0x3c;
    constexpr uint16_t for64Bits = 0x8664;
    constexpr uint16_t kindFor64Bits = 0x20b;
    constexpr uint16_t isLibrary = 0x2000;
    constexpr const char *noMod = "This is not a mod file";
    const auto *const start = partOf<Loose<uint16_t>>(file, 0);
    const auto *const place = partOf<Loose<uint32_t>>(file, placeOfHeader);
    if (!start || !place || start->value != startOfProgram) {
        return noMod;
    }
    headers.file = partOf<FileHeader>(file, place->value);
    if (!headers.file || headers.file->signature != signature) {
        return noMod;
    }
    if (headers.file->machine != for64Bits) {
        return "It is made for 32-bit games";
    }
    const uint64_t optional = uint64_t{place->value} + sizeof(FileHeader);
    headers.optional = partOf<OptionalHeader>(file, optional);
    if (!headers.optional || headers.optional->kind != kindFor64Bits ||
        headers.file->optionalSize < sizeof(OptionalHeader)) {
        return noMod;
    }
    if ((headers.file->flags & isLibrary) == 0) {
        return "It is a program and not a mod";
    }
    headers.directories = partOf<Directory>(file, optional + sizeof(OptionalHeader), headers.optional->directoryCount);
    headers.place = static_cast<uint32_t>(optional + headers.file->optionalSize);
    headers.sections = partOf<Section>(file, headers.place, headers.file->sectionCount);
    if (!headers.directories || !headers.sections || headers.optional->headerSize > headers.optional->imageSize ||
        !partOf<uint8_t>(file, 0, headers.optional->headerSize)) {
        return "The file is broken";
    }
    if (headers.optional->imageSize == 0 || headers.optional->imageSize > mostImage) {
        return "It is too large";
    }
    return nullptr;
}

/* The addresses in it are made for another place. */
const char *relocate(const Image &image, uint64_t distance) {
    constexpr uint16_t nothing = 0;
    constexpr uint16_t address = 10;
    struct __attribute__((packed)) Block {
        uint32_t place;
        uint32_t size;
    };
    const Directory &all = image.directory(DirectoryId::Relocations);
    uint64_t at = all.place;
    const uint64_t end = at + all.size;
    while (at + sizeof(Block) <= end) {
        const auto *const block = image.at<Block>(at);
        if (!block || block->size < sizeof(Block)) {
            break;
        }
        for (uint64_t entry = at + sizeof(Block); entry + sizeof(uint16_t) <= at + block->size;
             entry += sizeof(uint16_t)) {
            const auto *const code = image.at<Loose<uint16_t>>(entry);
            if (!code) {
                return "The file is broken";
            }
            const auto kind = static_cast<uint16_t>(code->value >> 12U);
            uint8_t *const target = image.at(uint64_t{block->place} + (code->value & 0xfffU), sizeof(uint64_t));
            if (kind == nothing) {
                continue;
            }
            if (kind != address || !target) {
                return "The file is broken";
            }
            uint64_t value = 0;
            __builtin_memcpy(&value, target, sizeof value);
            value += distance;
            __builtin_memcpy(target, &value, sizeof value);
        }
        at += block->size;
    }
    return nullptr;
}

} // namespace

const char *Image::text(uint64_t place) const {
    for (uint64_t at = place; at < size; at++) {
        if (bytes[at] == 0) {
            return reinterpret_cast<const char *>(bytes + place);
        }
    }
    return "";
}

const void *Image::exported(const char *name) const {
    const auto *const table =
        directory(DirectoryId::Exports).size != 0 ? at<Exports>(directory(DirectoryId::Exports).place) : nullptr;
    if (!table) {
        return nullptr;
    }
    for (uint32_t i = 0; i < table->nameCount; i++) {
        const auto *const place = at<Loose<uint32_t>>(uint64_t{table->names} + (uint64_t{i} * sizeof(uint32_t)));
        const auto *const number = at<Loose<uint16_t>>(uint64_t{table->numbers} + (uint64_t{i} * sizeof(uint16_t)));
        if (!place || !number) {
            return nullptr;
        }
        if (sameText(text(place->value), name)) {
            const auto *const function =
                at<Loose<uint32_t>>(uint64_t{table->functions} + (uint64_t{number->value} * sizeof(uint32_t)));
            return function && number->value < table->functionCount ? at<uint8_t>(function->value) : nullptr;
        }
    }
    return nullptr;
}

uint32_t sizeOfImage(List<const uint8_t> file, const char *&problem) {
    Headers headers;
    problem = readHeaders(file, headers);
    return problem ? 0 : headers.optional->imageSize;
}

const char *mapImage(List<const uint8_t> file, uint8_t *memory, Image &image) {
    Headers headers;
    if (const char *const problem = readHeaders(file, headers)) {
        return problem;
    }
    image = {.bytes = memory,
             .size = headers.optional->imageSize,
             .entry = headers.optional->entry,
             .sections = headers.place,
             .sectionCount = headers.file->sectionCount};
    for (uint32_t i = 0; i < headers.optional->directoryCount && i < static_cast<uint32_t>(count(image.directories));
         i++) {
        image.directories[i] = headers.directories[i];
    }
    if (image.directory(DirectoryId::DotNet).size != 0) {
        return "It is made with .NET, which does not run here";
    }
    __builtin_memcpy(memory, file.begin(), headers.optional->headerSize);
    for (uint32_t i = 0; i < image.sectionCount; i++) {
        const Section &section = headers.sections[i];
        const uint32_t size = section.size != 0 && section.size < section.fileSize ? section.size : section.fileSize;
        if (size == 0) {
            continue;
        }
        uint8_t *const target = image.at(section.place, size);
        const auto *const source = partOf<uint8_t>(file, section.filePlace, size);
        if (!target || !source) {
            return "The file is broken";
        }
        __builtin_memcpy(target, source, size);
    }
    if (image.entry >= image.size) {
        return "The file is broken";
    }
    constexpr uint16_t isFixed = 1;
    const uint64_t distance = reinterpret_cast<uint64_t>(memory) - headers.optional->base;
    if (distance != 0 && (headers.file->flags & isFixed) != 0) {
        return "It cannot be moved to a free place in memory";
    }
    return relocate(image, distance);
}

const char *connectImage(const Image &image, FindFunction find, void *data) {
    constexpr uint64_t isNumber = uint64_t{1} << 63U;
    constexpr uint64_t beforeName = 2;
    if (image.directory(DirectoryId::Imports).size == 0) {
        return nullptr;
    }
    for (uint64_t at = image.directory(DirectoryId::Imports).place;; at += sizeof(ImportedLibrary)) {
        const auto *const library = image.at<ImportedLibrary>(at);
        if (!library) {
            return "The file is broken";
        }
        if (library->library == 0 || library->addresses == 0) {
            return nullptr;
        }
        const char *const file = image.text(library->library);
        const uint64_t names = library->names != 0 ? library->names : library->addresses;
        for (uint64_t i = 0;; i += sizeof(uint64_t)) {
            const auto *const wanted = image.at<Loose<uint64_t>>(names + i);
            auto *const address = image.at<Loose<uint64_t>>(uint64_t{library->addresses} + i);
            if (!wanted || !address) {
                return "The file is broken";
            }
            if (wanted->value == 0) {
                break;
            }
            const char *const name =
                (wanted->value & isNumber) != 0 ? "a function without a name" : image.text(wanted->value + beforeName);
            const void *const function = find(file, name, data);
            if (!function) {
                return ""; /* it said why */
            }
            address->value = reinterpret_cast<uint64_t>(function);
        }
    }
}

/*
 * mov register, gs:[place] has its place as a number, and is 9 bytes, or 8 for half a register. The same read from an
 * address that is counted from the instruction is two bytes shorter.
 */
int32_t moveThreadReads(const Image &image, const ThreadBlock &block) {
    constexpr uint8_t threadPrefix = 0x65;
    constexpr uint8_t move = 0x8b;
    constexpr uint8_t placeOnly = 0x25;
    constexpr uint8_t fromHere = 0x05;
    constexpr uint8_t nothing[] = {0x66, 0x90};
    int32_t moved = 0;
    const auto *const sections =
        reinterpret_cast<const Section *>(image.at(image.sections, uint64_t{image.sectionCount} * sizeof(Section)));
    for (uint32_t i = 0; sections && i < image.sectionCount; i++) {
        const uint32_t size = sections[i].size > sections[i].fileSize ? sections[i].size : sections[i].fileSize;
        uint8_t *const code = image.at(sections[i].place, size);
        if ((sections[i].flags & Section::isCode) == 0 || !code) {
            continue;
        }
        for (uint32_t at = 0; at + 9 <= size; at++) {
            const bool isWide = (code[at + 1] & 0xf0U) == 0x40;
            uint8_t *const instruction = code + at + (isWide ? 2 : 1);
            if (code[at] != threadPrefix || instruction[0] != move || (instruction[1] & 0xc7U) != 0x04 ||
                instruction[2] != placeOnly) {
                continue;
            }
            uint32_t place = 0;
            __builtin_memcpy(&place, instruction + 3, sizeof place);
            if (place >= sizeof(ThreadBlock)) {
                continue;
            }
            uint8_t made[9];
            uint32_t length = 0;
            if (isWide) {
                made[length++] = code[at + 1] & 0xfdU; /* without the bit for a register that is not used now */
            }
            made[length++] = move;
            made[length++] = static_cast<uint8_t>((instruction[1] & 0x38U) | fromHere);
            const auto *const next = code + at + length + sizeof(int32_t);
            const auto distance = static_cast<int32_t>(reinterpret_cast<const uint8_t *>(&block) + place - next);
            __builtin_memcpy(made + length, &distance, sizeof distance);
            length += sizeof distance;
            __builtin_memcpy(made + length, nothing, sizeof nothing);
            length += sizeof nothing;
            __builtin_memcpy(code + at, made, length);
            at += length - 1;
            moved++;
        }
    }
    return moved;
}

} // namespace ol::pc
