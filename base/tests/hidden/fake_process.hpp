#pragma once

#include "ol_loader/process.hpp"

#include <functional>
#include <string>
#include <vector>

/* What the fake process says about itself. */
struct FakeProcess {
    std::vector<ol::loader::MemoryRange> memory;
    std::string title;
    std::string version;
    uint64_t base = 0;
    int slotWrites = 0;
    int failingSlotWrite = 0;                      /* counts from 1 */
    bool canPatch = false;                         /* as on a console that shows the code */
    std::function<void(uint64_t address)> onPatch; /* the game runs on after each of them */
};
extern FakeProcess fakeProcess;
