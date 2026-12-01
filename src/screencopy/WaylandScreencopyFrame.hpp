#pragma once

#include <hyprtoolkit/core/Screencopy.hpp>
#include <hyprtoolkit/types/ImageTypes.hpp>

#include <aquamarine/allocator/GBM.hpp>
#include <hyprutils/math/Misc.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    class IRendererTexture;

    class CWaylandScreencopyFrame : public IScreencopyFrame {
      public:
        CWaylandScreencopyFrame(SP<Aquamarine::IBuffer> buffer, SP<Aquamarine::CGBMAllocator> allocator, Hyprutils::Math::eTransform transform);
        virtual ~CWaylandScreencopyFrame() = default;

        virtual Hyprutils::Math::Vector2D                     size();
        virtual std::expected<SDMABUF, eScreencopyError>      exportDMABUF();
        virtual std::expected<SPixelBuffer, eScreencopyError> readPixels(const std::optional<Hyprutils::Math::CBox>& region = std::nullopt);

        // null if it can't be imported. Every call makes a new one, the fit mode is a part of the texture.
        SP<IRendererTexture> texture(eImageFitMode fitMode);

      private:
        // the app can hold on to this past the platform, and the buffer can't outlive its gbm device. Has to be above the buffer.
        SP<Aquamarine::CGBMAllocator> m_allocator;
        SP<Aquamarine::IBuffer>       m_buffer;
        Hyprutils::Math::eTransform   m_transform = Hyprutils::Math::HYPRUTILS_TRANSFORM_NORMAL;
    };
}
