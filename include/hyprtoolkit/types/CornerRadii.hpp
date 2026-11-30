#pragma once

namespace Hyprtoolkit {
    struct SCornerRadii {
        int  topLeft     = 0;
        int  topRight    = 0;
        int  bottomRight = 0;
        int  bottomLeft  = 0;

        bool operator==(const SCornerRadii&) const = default;
    };
}
