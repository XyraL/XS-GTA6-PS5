#pragma once

#include "ol/ol.hpp"

/* What the game draws a vehicle with, one inside the other. All are 0 when it has none. */
struct VehicleDrawing {
    uintptr_t data = 0;
    uintptr_t owner = 0;
    uintptr_t drawing = 0;
};

/* For the object of a vehicle. */
inline VehicleDrawing drawingOf(uintptr_t object) {
    constexpr uintptr_t flagBits = 0xf;
    auto *const find = menu::addresses::vehicleDrawing.function<uintptr_t(uint32_t number)>();
    VehicleDrawing found;
    found.data = find && object ? find(ol::memory::read<uint32_t>(object + ol::values::entityId.get())) : 0;
    found.owner = found.data ? ol::memory::read<uintptr_t>(found.data + 8) & ~flagBits : 0;
    found.drawing = found.owner ? ol::memory::readPointer(found.owner + 0x28) : 0;
    return found;
}
