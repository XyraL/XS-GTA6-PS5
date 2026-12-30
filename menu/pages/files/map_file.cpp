#include "common/entity_size.hpp"
#include "common/spawned.hpp"
#include "files/files.hpp"
#include "vehicle/saved_car.hpp"

using namespace ol;

/*
 * A map is a list of things and where they are. The elements have the names that Menyoo gave them for GTA 5, as many
 * tools write these: a SpoonerPlacements with a Placement for each thing. Maps that are saved here have two more, Scale
 * and Parts.
 */

namespace xmlFiles::maps {

namespace {

/* As in the files. */
enum class Kind : int32_t { None = 0, Person = 1, Vehicle = 2, Object = 3 };

struct Placement {
    uint64_t model = 0;
    Kind kind = Kind::Object;
    Vec3 position;
    Vec3 angles; /* degrees: pitch, roll, yaw */
    float size = 1.0F;
    bool isHeld = true;
    bool isHidden = false;
    uint32_t parts[mostWornParts] = {}; /* of a vehicle, up to the first 0 */
};

/* How something is turned. */
struct Turn {
    Vec3 right;
    Vec3 forward;
    Vec3 up;

    /* As the scripts of the games do it: first around the way it goes, then the nose up, then around the world's up. */
    static Turn of(const Vec3 &angles) {
        const float pitch = angles.x * degree;
        const float roll = angles.y * degree;
        const float yaw = angles.z * degree;
        const Vec3 forward = {.x = -sin(yaw) * cos(pitch), .y = cos(yaw) * cos(pitch), .z = sin(pitch)};
        const Vec3 right = {.x = (cos(yaw) * cos(roll)) - (sin(yaw) * sin(pitch) * sin(roll)),
                            .y = (sin(yaw) * cos(roll)) + (cos(yaw) * sin(pitch) * sin(roll)),
                            .z = -cos(pitch) * sin(roll)};
        const Vec3 up = {.x = (right.y * forward.z) - (right.z * forward.y),
                         .y = (right.z * forward.x) - (right.x * forward.z),
                         .z = (right.x * forward.y) - (right.y * forward.x)};
        return {.right = right, .forward = forward, .up = up};
    }

    [[nodiscard]] Vec3 angles() const {
        const float flat = forward.horizontalLength();
        const float yaw = headingOf(forward.x, forward.y);
        return {.x = angleOf(forward.z, flat) / degree, .y = angleOf(-right.z, up.z) / degree, .z = yaw / degree};
    }

  private:
    /* From across and along, like atan2. */
    static float angleOf(float across, float along) {
        const float angle = headingOf(-across, along);
        return angle > pi ? angle - fullTurn : angle;
    }
};

constexpr int32_t mostPlaced = 400;
constexpr float farAway = 250.0F; /* metres, where the game does not make anything */

FixedList<Placement, mostPlaced> placements;
Spawned<Entity, mostPlaced> placed;
int32_t next; /* the one to place now */
int32_t made;
int32_t missing; /* of which the game does not have the model */
int32_t failed;
int32_t tooMany; /* that did not fit in the list */
bool isMaking;
bool isBroken; /* the file ends too early */
uint32_t startAt;

/* --- Reading ---------------------------------------------------------------------------------- */

/* Three numbers in elements of their own. */
bool readPart(const XmlReader &xml, Vec3 &out, const char *x, const char *y, const char *z) {
    if (xml.isEnd(x)) {
        out.x = xml.number();
    } else if (xml.isEnd(y)) {
        out.y = xml.number();
    } else if (xml.isEnd(z)) {
        out.z = xml.number();
    } else {
        return false;
    }
    return true;
}

struct ReadMap {
    Vec3 reference;
    bool hasReference = false;
};

void addPlacement(Placement placement, const char *number, const char *name) {
    placement.model = modelOf(number, name);
    if (placement.model == 0) {
        missing++;
    } else if (!placements.add(placement)) {
        tooMany++;
    }
}

ReadMap read(List<const char> text) {
    ReadMap map;
    Placement now;
    char number[24] = {};
    char name[64] = {};
    XmlReader xml(text);
    while (xml.next()) {
        const char *const around = xml.parent();
        if (xml.isStart("Placement")) {
            now = {};
            number[0] = '\0';
            name[0] = '\0';
        } else if (xml.isEnd("Placement")) {
            addPlacement(now, number, name);
        } else if (sameText(around, "ReferenceCoords")) {
            map.hasReference |= readPart(xml, map.reference, "X", "Y", "Z");
        } else if (sameText(around, "PositionRotation")) {
            if (!readPart(xml, now.position, "X", "Y", "Z")) {
                readPart(xml, now.angles, "Pitch", "Roll", "Yaw");
            }
        } else if (!sameText(around, "Placement")) {
            continue;
        } else if (xml.isEnd("ModelHash")) {
            copyText(number, xml.text());
        } else if (xml.isEnd("HashName")) {
            copyText(name, xml.text());
        } else if (xml.isEnd("Type")) {
            now.kind = static_cast<Kind>(static_cast<int32_t>(xml.number(3.0F)));
        } else if (xml.isEnd("FrozenPos")) {
            now.isHeld = xml.isTrue();
        } else if (xml.isEnd("IsVisible")) {
            now.isHidden = !xml.isTrue();
        } else if (xml.isEnd("Scale")) {
            now.size = xml.number(1.0F);
        } else if (xml.isEnd("Parts")) {
            readNumbers(xml.text(), now.parts);
        }
    }
    isBroken = !xml.isWhole();
    return map;
}

/* --- Placing ---------------------------------------------------------------------------------- */

void finish(const Entity &entity) {
    isMaking = false;
    if (next >= placements.size()) {
        return; /* the map was removed in the meantime, and this one is gone with everything that was spawned */
    }
    const Placement &placement = placements[next++];
    if (!entity) {
        failed++;
        return;
    }
    made++;
    placed.add(entity);
    natives::entityKeep.call(entity, true, 0);
    if (placement.kind == Kind::Object) {
        menu::natives::entityHold.call(entity, placement.isHeld);
        constexpr float least = 0.05F;
        constexpr float most = 20.0F;
        if (placement.size != 1.0F && placement.size >= least && placement.size <= most) {
            menu::natives::objectScale.call(entity, placement.size);
        }
    } else if (placement.isHeld) {
        entity.setFrozen(true);
    }
    if (placement.isHidden) {
        entity.setVisible(false);
    }
}

void dress(const Vehicle &vehicle, const Placement &placement) {
    VehiclePart parts[mostWornParts];
    int32_t used = 0;
    for (const uint32_t id : placement.parts) {
        if (const VehiclePart part = partOf(id)) {
            parts[used++] = part;
        }
    }
    if (used > 0) {
        vehicle.wear({parts, used});
    }
}

/* False while the game still makes something else. */
bool start(const Placement &placement) {
    const Turn turn = Turn::of(placement.angles);
    if (placement.kind == Kind::Vehicle) {
        return requestVehicle({.model = static_cast<VehicleModel>(placement.model),
                               .position = placement.position,
                               .forward = turn.forward,
                               .inTheAir = true},
                              [](const Vehicle &vehicle, VehicleResult /*result*/) {
                                  if (vehicle && next < placements.size()) {
                                      dress(vehicle, placements[next]);
                                  }
                                  finish(vehicle);
                              });
    }
    if (placement.kind == Kind::Person) {
        return requestPerson({.model = placement.model, .position = placement.position, .forward = turn.forward},
                             [](const Person &person) { finish(person); });
    }
    return requestProp(
        {.model = placement.model, .position = placement.position, .forward = turn.forward, .up = turn.up},
        [](const Entity &prop) { finish(prop); });
}

/* The game's list of models may not have objects in it. One that is certainly there tells. */
bool isMissing(uint64_t model) {
    static constexpr uint64_t certain = hashOf("prop_am_roadcone_01a");
    return isModelInGame(certain) && !isModelInGame(model);
}

} // namespace

bool load(List<const char> text, bool beforePlayer) {
    constexpr float ahead = 8.0F; /* metres */
    constexpr float middle = 1.0F;
    placements.clear();
    next = 0;
    made = 0;
    missing = 0;
    failed = 0;
    tooMany = 0;
    const ReadMap map = read(text);
    if (placements.isEmpty()) {
        return false;
    }
    const Player player = Player::current();
    const Vec3 reference =
        map.hasReference && map.reference.lengthSquared() > 0.0F ? map.reference : placements[0].position;
    if (beforePlayer) {
        const Vec3 ground = player.position() - Vec3{.z = middle};
        const Vec3 move = ground + (player.forward().horizontal().normalized() * ahead) - reference;
        for (Placement &placement : placements) {
            placement.position += move;
        }
    } else if (player.position().distance(reference) > farAway) {
        Player::teleport(reference + Vec3{.z = middle});
    }
    startAt = tickNumber();
    return true;
}

void frame() {
    constexpr uint32_t arriving = 60; /* ticks, for the world to load */
    while (!isMaking && next < placements.size() && tickNumber() - startAt > arriving) {
        const Placement &placement = placements[next];
        if (Player::current().distanceTo(placement.position) > farAway * 2.0F) {
            return; /* until the player is there */
        }
        if (isMissing(placement.model)) {
            missing++;
            next++;
            continue;
        }
        isMaking = true;
        isMaking = start(placement) && isMaking;
        return;
    }
}

bool removeAll() {
    const bool any = !placed.isEmpty() || next < placements.size();
    placements.clear();
    next = 0;
    placed.removeAll();
    made = 0;
    missing = 0;
    failed = 0;
    tooMany = 0;
    return any;
}

void forget() {
    placements.clear();
    placed.forgetAll();
    next = 0;
    made = 0;
    missing = 0;
    failed = 0;
    tooMany = 0;
    isMaking = false;
    isBroken = false;
}

void writeState(TextWriter &out) {
    if (placements.isEmpty() && missing == 0) {
        return;
    }
    out.append(made, " of ", placements.size() + tooMany, " placed");
    if (missing > 0) {
        out.append(", ", missing, " not in GTA 6");
    }
    if (failed > 0) {
        out.append(", ", failed, " did not load");
    }
    if (tooMany > 0) {
        out.append(", ", tooMany, " too many");
    }
    if (isBroken) {
        out.append(", the file is broken");
    }
}

/* --- Saving ------------------------------------------------------------------------------------ */

namespace {

void writeElement(TextWriter &out, const char *name, float value) {
    constexpr int32_t decimals = 4;
    out.append('<', name, '>').appendFixed(value, decimals).append("</", name, ">");
}

void writePlace(TextWriter &out, const Entity &entity) {
    const uintptr_t object = entity.object();
    const Vec3 place = objectPosition(object);
    const Vec3 up = memory::read<Vec3>(object + values::entityForward.get() + sizeof(Vec3));
    const Vec3 angles = Turn{.right = entity.right(), .forward = entity.forward(), .up = up}.angles();
    out.append("    <PositionRotation>");
    writeElement(out, "X", place.x);
    writeElement(out, "Y", place.y);
    writeElement(out, "Z", place.z);
    writeElement(out, "Pitch", angles.x);
    writeElement(out, "Roll", angles.y);
    writeElement(out, "Yaw", angles.z);
    out.append("</PositionRotation>\n");
}

void writeParts(TextWriter &out, const Vehicle &vehicle) {
    VehiclePart room[mostWornParts];
    out.append("    <Parts>");
    for (const VehiclePart &part : vehicle.parts(room)) {
        out.append(part.id, ' ');
    }
    out.append("</Parts>\n");
}

Kind kindOf(const Entity &entity) {
    switch (entity.kind()) {
    case EntityKind::Person:
        return Kind::Person;
    case EntityKind::Vehicle:
        return Kind::Vehicle;
    default:
        return Kind::Object;
    }
}

void writePlacement(TextWriter &out, const Entity &entity) {
    const Kind kind = kindOf(entity);
    out.append("  <Placement>\n    <ModelHash>", Hex{entity.model()}, "</ModelHash>\n    <Type>",
               static_cast<int32_t>(kind), "</Type>\n    <FrozenPos>", kind == Kind::Object ? "true" : "false",
               "</FrozenPos>\n");
    if (kind == Kind::Object) {
        const auto more = memory::read<float>(EntitySize::acrossOf(entity.object()));
        out.append("    ");
        writeElement(out, "Scale", 1.0F + more);
        out.append('\n');
    } else if (kind == Kind::Vehicle) {
        writeParts(out, entity.asVehicle());
    }
    writePlace(out, entity);
    out.append("  </Placement>\n");
}

} // namespace

int32_t save(TextWriter &out) {
    const Vec3 reference = Player::current().position() - Vec3{.z = 1.0F};
    out.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<SpoonerPlacements game=\"GTA 6\">\n"
               "  <Note>Made with Vexx</Note>\n  <ReferenceCoords>");
    writeElement(out, "X", reference.x);
    writeElement(out, "Y", reference.y);
    writeElement(out, "Z", reference.z);
    out.append("</ReferenceCoords>\n");
    int32_t saved = 0;
    for (const Entity &entity : madeEntities()) {
        if (!menu::natives::entityAttached.call<bool>(entity)) {
            writePlacement(out, entity);
            saved++;
        }
    }
    out.append("</SpoonerPlacements>\n");
    return saved;
}

} // namespace xmlFiles::maps
