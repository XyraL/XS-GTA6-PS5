#pragma once

#include "ol/ol.hpp"

/* For the row that tells whether there is a newer version. */
inline void writeUpdate(ol::TextWriter &out) {
    out.append(ol::version::menu);
    switch (ol::updateState()) {
    case ol::UpdateState::Newest:
        out.append(", the newest");
        break;
    case ol::UpdateState::Checking:
        out.append(", looking for a newer one");
        break;
    case ol::UpdateState::Loading:
        out.append(", loading ", ol::updateVersion());
        break;
    case ol::UpdateState::Ready:
        out.append(". ", ol::updateVersion(), " starts next time");
        break;
    case ol::UpdateState::Broken:
        out.append(". ", ol::updateVersion(), " did not start");
        break;
    default:
        break;
    }
}
