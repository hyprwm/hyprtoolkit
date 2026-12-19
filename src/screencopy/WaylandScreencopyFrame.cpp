#include "WaylandScreencopyFrame.hpp"

#include "../helpers/Transform.hpp"
#include "../renderer/Renderer.hpp"
#include "../renderer/RendererTexture.hpp"

#include <fcntl.h>

using namespace Hyprtoolkit;
using namespace Hyprutils::OS;

CWaylandScreencopyFrame::CWaylandScreencopyFrame(SP<Aquamarine::IBuffer> buffer, SP<Aquamarine::CGBMAllocator> allocator, eTransform transform) :
    m_allocator(allocator), m_buffer(buffer), m_transform(transform) {
    ;
}

Vector2D CWaylandScreencopyFrame::size() {
    return Transform::transformedSize(m_buffer->size, m_transform);
}

std::expected<SDMABUF, eScreencopyError> CWaylandScreencopyFrame::exportDMABUF() {
    const auto ATTRS = m_buffer->dmabuf();

    SDMABUF    result;
    result.size      = ATTRS.size;
    result.format    = ATTRS.format;
    result.modifier  = ATTRS.modifier;
    result.transform = m_transform;

    for (int i = 0; i < ATTRS.planes; ++i) {
        auto& plane = result.planes.emplace_back(SDMABUFPlane{
            .fd     = CFileDescriptor{fcntl(ATTRS.fds.at(i), F_DUPFD_CLOEXEC, 0)},
            .offset = ATTRS.offsets.at(i),
            .stride = ATTRS.strides.at(i),
        });

        if (!plane.fd.isValid())
            return std::unexpected(SCREENCOPY_ERROR_FAILED);
    }

    return result;
}

std::expected<Hyprtoolkit::SPixelBuffer, Hyprtoolkit::eScreencopyError> CWaylandScreencopyFrame::readPixels(const std::optional<CBox>& region) {
    const CBox FULL = {{}, size()};
    const auto BOX  = region ? region->copy().round().intersection(FULL) : FULL;
    if (BOX.empty())
        return std::unexpected(SCREENCOPY_ERROR_FAILED);

    const auto TEX = texture(IMAGE_FIT_MODE_STRETCH);
    if (!TEX)
        return std::unexpected(SCREENCOPY_ERROR_FAILED);

    auto pixels = g_renderer->readTexture(TEX, Transform::uprightToBuffer(BOX, FULL.size(), m_transform));
    if (pixels.empty())
        return std::unexpected(SCREENCOPY_ERROR_FAILED);

    if (m_transform != HYPRUTILS_TRANSFORM_NORMAL)
        pixels = Transform::pixelsToUpright(pixels, BOX.size(), m_transform);

    return SPixelBuffer{.size = BOX.size(), .data = std::move(pixels)};
}

SP<IRendererTexture> CWaylandScreencopyFrame::texture(eImageFitMode fitMode) {
    if (!g_renderer)
        return nullptr;

    return g_renderer->importTexture({.attrs = m_buffer->dmabuf(), .fitMode = fitMode, .transform = m_transform});
}
