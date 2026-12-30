#include "files/files.hpp"
#include "ol/vehicle_list.hpp"
#include "self/wardrobe.hpp"
#include "vehicle/saved_car.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

bool isHexText(const char *text) {
    return text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
}

uint64_t readHex(const char *text) {
    uint64_t value = 0;
    for (const char *at = text + 2; *at != '\0'; at++) {
        const char letter = *at >= 'A' && *at <= 'F' ? static_cast<char>(*at + ('a' - 'A')) : *at;
        const bool isDigit = letter >= '0' && letter <= '9';
        if (!isDigit && (letter < 'a' || letter > 'f')) {
            return 0;
        }
        value = (value << 4U) | static_cast<uint64_t>(isDigit ? letter - '0' : letter - 'a' + 10);
    }
    return value;
}

} // namespace

/* The numbers of GTA 5 have half as many digits, and mean nothing here. Its names may still be right. */
uint64_t xmlFiles::modelOf(const char *number, const char *name) {
    const uint64_t model = isHexText(number) ? readHex(number) : 0;
    if (model > UINT32_MAX) {
        return model;
    }
    return *name != '\0' && !isHexText(name) ? hashOf(name) : 0;
}

int32_t xmlFiles::readNumbers(const char *text, List<uint32_t> out) {
    int32_t used = 0;
    while (*text != '\0' && used < out.size()) {
        const char *const start = text;
        while (*text != '\0' && *text != ' ' && *text != ',' && *text != '\n' && *text != '\r' && *text != '\t') {
            text++;
        }
        int64_t number = 0;
        if (text != start && parseInteger(start, static_cast<size_t>(text - start), number) && number > 0 &&
            number <= int64_t{UINT32_MAX}) {
            out[used++] = static_cast<uint32_t>(number);
        }
        text += *text != '\0' ? 1 : 0;
    }
    return used;
}

/* --- Cars ------------------------------------------------------------------------------------- */

bool xmlFiles::loadCar(List<const char> text) {
    static VehiclePart parts[mostWornParts];
    char number[24] = {};
    char name[64] = {};
    int32_t partCount = 0;
    for (XmlReader xml(text); xml.next();) {
        if (xml.isEnd("ModelHash")) {
            copyText(number, xml.text());
        } else if (xml.isEnd("HashName")) {
            copyText(name, xml.text());
        } else if (xml.isEnd("Parts")) {
            uint32_t ids[mostWornParts];
            const int32_t found = readNumbers(xml.text(), ids);
            partCount = 0;
            for (int32_t i = 0; i < found; i++) {
                if (const VehiclePart part = partOf(ids[i])) {
                    parts[partCount++] = part;
                }
            }
        } else if (xml.isEnd("Vehicle")) {
            break;
        }
    }
    const uint64_t model = modelOf(number, name);
    if (model == 0 || infoOf(static_cast<VehicleModel>(model)) == nullptr) {
        showHelp("GTA 6 does not have the car of this file.");
        return false;
    }
    spawnVehicle(static_cast<VehicleModel>(model), {}, {parts, partCount});
    return true;
}

bool xmlFiles::saveCar(TextWriter &out) {
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle) {
        showHelp("Get in a vehicle first.");
        return false;
    }
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    out.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Vehicle game=\"GTA 6\">\n  <Name>");
    appendXml(out, info ? nameOf(*info) : "A vehicle");
    out.append("</Name>\n  <ModelHash>", Hex{vehicle.model()}, "</ModelHash>\n  <Parts>");
    VehiclePart room[mostWornParts];
    for (const VehiclePart &part : vehicle.parts(room)) {
        out.append(part.id, ' ');
    }
    out.append("</Parts>\n</Vehicle>\n");
    return true;
}

/* --- Outfits ---------------------------------------------------------------------------------- */

bool xmlFiles::loadOutfit(List<const char> text) {
    uint32_t numbers[64] = {};
    int32_t found = 0;
    for (XmlReader xml(text); xml.next();) {
        if (xml.isEnd("Pieces")) {
            found = readNumbers(xml.text(), numbers);
        }
    }
    if (found < 2) {
        showHelp("This outfit is not for GTA 6.");
        return false;
    }
    if (!wearOutfit({numbers, found})) {
        showHelp("This outfit does not fit this character.");
        return false;
    }
    return true;
}

bool xmlFiles::saveOutfit(TextWriter &out) {
    out.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Outfit game=\"GTA 6\">\n  <Pieces>");
    int32_t pieces = 0;
    for (const uint32_t number : wornOutfit()) {
        if (number == 0) {
            break;
        }
        out.append(number, ' ');
        pieces++;
    }
    out.append("</Pieces>\n</Outfit>\n");
    if (pieces < 2) {
        showHelp("There are no clothes to save.");
        return false;
    }
    return true;
}
