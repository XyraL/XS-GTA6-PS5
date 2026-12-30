#include "ol/code_hook.hpp"

#include "core/host.hpp"
#include "ol/log.hpp"

namespace ol {

namespace {

using Request = CodeHookBox::Request;
using State = CodeHookBox::State;

/* The one for this place, or a free one, or nullptr when all are in use. */
Request *requestFor(uint64_t place) {
    for (Request &request : host()->shared->codeHooks.requests) {
        if (request.state == State::Free || request.place == place) {
            return &request;
        }
    }
    return nullptr;
}

bool isInState(uintptr_t place, State wanted) {
    const Request *const request = requestFor(place);
    if (!request) {
        return false;
    }
    State state;
    __atomic_load(&request->state, &state, __ATOMIC_ACQUIRE);
    return state == wanted && request->place == place;
}

} // namespace

void CodeHook::install() const {
    if (place_.isKnown()) {
        installAt(place_.get());
    }
}

bool CodeHook::isInstalled() const {
    return place_.isKnown() && isInstalledAt(place_.get());
}

bool CodeHook::isRefused() const {
    return place_.isKnown() && isRefusedAt(place_.get());
}

void CodeHook::installAt(uintptr_t place) const {
    static_assert(sizeof code_ == CodeHookBox::mostCode);
    Request *const request = requestFor(place);
    if (!request) {
        static bool isTold;
        if (!isTold) {
            log("[ol] too many hooks in the code of the game");
        }
        isTold = true;
        return;
    }
    if (request->state != State::Free) {
        return;
    }
    request->place = place;
    request->routine = reinterpret_cast<uint64_t>(routine_);
    request->codeSize = codeSize_;
    for (uint32_t i = 0; i < codeSize_; i++) {
        request->code[i] = code_[i];
    }
    State asked = State::Asked;
    __atomic_store(&request->state, &asked, __ATOMIC_RELEASE);
}

bool CodeHook::isInstalledAt(uintptr_t place) const {
    return isInState(place, State::Installed);
}

bool CodeHook::isRefusedAt(uintptr_t place) const {
    return isInState(place, State::Refused);
}

} // namespace ol
