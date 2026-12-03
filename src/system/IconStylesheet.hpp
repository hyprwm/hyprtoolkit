#pragma once

#include <string>

namespace Hyprtoolkit {
    class CPalette;

    // recolors icons following the KDE color scheme convention (ColorScheme-* classes) to the palette
    std::string iconStylesheet(const CPalette& palette);
}
