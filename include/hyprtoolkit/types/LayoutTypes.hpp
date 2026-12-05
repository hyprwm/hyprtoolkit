#pragma once

#include <cstdint>

namespace Hyprtoolkit {
    // where children go across the layout, so vertically in a row and horizontally in a column
    enum eLayoutAlign : uint8_t {
        HT_LAYOUT_ALIGN_START = 0,
        HT_LAYOUT_ALIGN_CENTER,
        HT_LAYOUT_ALIGN_END,
        HT_LAYOUT_ALIGN_STRETCH, // as big as the layout
    };

    // where the space that's left along the layout goes. A growing child takes all of it
    enum eLayoutJustify : uint8_t {
        HT_LAYOUT_JUSTIFY_START = 0,
        HT_LAYOUT_JUSTIFY_CENTER,
        HT_LAYOUT_JUSTIFY_END,
        HT_LAYOUT_JUSTIFY_SPACE_BETWEEN,
    };
}
