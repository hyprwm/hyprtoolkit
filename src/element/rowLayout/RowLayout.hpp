#include <hyprtoolkit/element/RowLayout.hpp>

#include "../../helpers/Memory.hpp"

namespace Hyprtoolkit {
    struct SRowLayoutData {
        CDynamicSize   size    = CDynamicSize(CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1});
        size_t         gap     = 0;
        eLayoutAlign   align   = HT_LAYOUT_ALIGN_CENTER;
        eLayoutJustify justify = HT_LAYOUT_JUSTIFY_START;
    };

    struct SRowLayoutImpl {
        SRowLayoutData        data;

        WP<CRowLayoutElement> self;
    };
}
