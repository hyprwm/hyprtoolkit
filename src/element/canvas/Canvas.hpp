#pragma once

#include <hyprtoolkit/element/Canvas.hpp>

#include <hyprgraphics/cairo/CairoSurface.hpp>
#include <hyprutils/math/Region.hpp>

#include "../../helpers/Memory.hpp"

namespace Hyprtoolkit {
    class IRendererTexture;

    struct SCanvasData {
        canvasDrawFn draw;
        CDynamicSize size{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}};
    };

    struct SCanvasImpl {
        SCanvasData                     data;

        WP<CCanvasElement>              self;

        SP<Hyprgraphics::CCairoSurface> surface;
        SP<IRendererTexture>            tex;
        float                           scale = 1.F;

        // what has to be drawn, in pixels
        Hyprutils::Math::CRegion pending;
    };
}
