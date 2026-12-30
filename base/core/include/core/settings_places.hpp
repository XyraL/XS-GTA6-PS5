#pragma once

#include "ol/types.hpp"

namespace ol {

/*
 * Where the game makes the pages of its settings. The loader looks for them in the game's code, because they are at
 * another place in every version. All of it is 0 when one of them is missing, or when the code cannot be read, except
 * for what tells that.
 */
struct SettingsPlaces {
    /* The first thing that could not be found. */
    enum class Missing : uint8_t { Code, Tabs, Page, Text, Nothing };

    /* Functions. */
    uint64_t findText;    /* the text for a number */
    uint64_t fillPage;    /* makes the rows of a page */
    uint64_t visitMember; /* looks at one setting, and makes its row when it is on the page */
    uint64_t allocate;
    uint64_t beginTab;
    uint64_t addTab;

    /* In the function that makes the tabs, where it starts with one of them. */
    uint64_t tabs;
    int64_t selectedPlace; /* from rbp there: a pointer to the number of the tab to show first */

    /* What a tab consists of. */
    uint64_t tabKind;
    uint64_t tabInnerKind;
    uint32_t pane;

    Missing missing;

    [[nodiscard]] constexpr bool isKnown() const { return tabs != 0; }
};

} // namespace ol
