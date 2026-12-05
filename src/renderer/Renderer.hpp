#pragma once

#include <hyprtoolkit/palette/Color.hpp>
#include <hyprtoolkit/palette/Gradient.hpp>
#include <hyprtoolkit/types/CornerRadii.hpp>
#include <hyprtoolkit/types/ImageTypes.hpp>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Misc.hpp>
#include <hyprutils/math/Region.hpp>
#include <hyprgraphics/cairo/CairoSurface.hpp>
#include <hyprgraphics/color/Color.hpp>
#include <hyprgraphics/resource/resources/AsyncResource.hpp>
#include <aquamarine/buffer/Buffer.hpp>

#include "../helpers/Memory.hpp"

#include "Polygon.hpp"

using namespace Hyprutils::Math;
using namespace Hyprgraphics;

namespace Hyprtoolkit {
    class IToolkitWindow;
    class IRendererTexture;
    class CSyncTimeline;

    class IRenderer {
      public:
        IRenderer()          = default;
        virtual ~IRenderer() = default;

        struct SRectangleRenderData {
            CBox         box;
            CHyprColor   color;
            SCornerRadii rounding;
        };

        struct STextureData {
            ASP<Hyprgraphics::IAsyncResource> resource;
            eImageFitMode                     fitMode = IMAGE_FIT_MODE_STRETCH;
        };

        struct SImportData {
            Aquamarine::SDMABUFAttrs attrs;
            eImageFitMode            fitMode   = IMAGE_FIT_MODE_STRETCH;
            eTransform               transform = HYPRUTILS_TRANSFORM_NORMAL; // of the buffer, undone when rendering
        };

        struct STextureRenderData {
            CBox                      box;
            SP<IRendererTexture>      texture;
            float                     a = 1.F;
            SCornerRadii              rounding;
            std::optional<CHyprColor> tint;
            bool                      tintGrayscaleOnly = false;
        };

        struct SBorderRenderData {
            CBox               box;
            CGradientValueData gradient;
            SCornerRadii       rounding;
            int                thick = 0;
        };

        struct SPolygonRenderData {
            CBox       box;
            CHyprColor color = {1, 1, 1, 1};
            CPolygon   poly;
        };

        struct SLineRenderData {
            CBox                        box;
            const std::vector<Vector2D> points;
            CHyprColor                  color = {1, 1, 1, 1};
            int                         thick = 2;
        };

        virtual void                 beginRendering(SP<IToolkitWindow> window, SP<Aquamarine::IBuffer> buf) = 0;
        virtual void                 beginRenderingExternal(SP<IToolkitWindow> window, uint32_t bufferAge)  = 0;
        virtual void                 render(bool ignoreSync = false)                                        = 0;
        virtual void                 endRendering()                                                         = 0;
        virtual void                 renderRectangle(const SRectangleRenderData& data)                      = 0;
        virtual SP<IRendererTexture> uploadTexture(const STextureData& data)                                = 0;
        virtual SP<IRendererTexture> importTexture(const SImportData& data)                                 = 0; // null if it can't be

        // from an ARGB32 surface, null if it's broken or too big
        virtual SP<IRendererTexture> createTexture(CCairoSurface& surface) = 0;

        // uploads a region of the surface, which has to have the same size as the texture. Both only while rendering
        virtual void              updateTexture(const SP<IRendererTexture>& texture, CCairoSurface& surface, const CRegion& region) = 0;

        virtual void              renderTexture(const STextureRenderData& data) = 0;
        virtual void              renderBorder(const SBorderRenderData& data)   = 0;
        virtual void              renderPolygon(const SPolygonRenderData& data) = 0;
        virtual void              renderLine(const SLineRenderData& data)       = 0;
        virtual void              signalRenderPoint(SP<CSyncTimeline> timeline) = 0;

        virtual SP<CSyncTimeline> exportSync(SP<Aquamarine::IBuffer> buf) = 0;

        virtual bool              explicitSyncSupported() = 0;

        virtual int               getMaxTextureSize() = 0;

        // box is in the texture's storage, so before its transform. Returns packed RGBA8, empty if it failed.
        virtual std::vector<uint8_t> readTexture(const SP<IRendererTexture>& texture, const CBox& box) = 0;

        // explicit modifiers that importTexture() takes for the format
        virtual std::vector<uint64_t> importableModifiers(uint32_t drmFormat) = 0;
    };

    inline SP<IRenderer> g_renderer;
}
