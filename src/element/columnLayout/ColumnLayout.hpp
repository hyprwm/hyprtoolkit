#include <hyprtoolkit/element/ColumnLayout.hpp>

#include "../../helpers/Memory.hpp"

namespace Hyprtoolkit {
    struct SColumnLayoutData {
        CDynamicSize   size    = CDynamicSize(CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1});
        size_t         gap     = 0;
        eLayoutAlign   align   = HT_LAYOUT_ALIGN_CENTER;
        eLayoutJustify justify = HT_LAYOUT_JUSTIFY_START;
    };

    struct SColumnLayoutImpl {
        SColumnLayoutData        data;

        WP<CColumnLayoutElement> self;
    };
}
