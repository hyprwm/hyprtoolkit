#include "WaylandScreencopyFrame.hpp"

#include "../helpers/Transform.hpp"
#include "../renderer/Renderer.hpp"
#include "../renderer/RendererTexture.hpp"

using namespace Hyprtoolkit;

CWaylandScreencopyFrame::CWaylandScreencopyFrame(SP<Aquamarine::IBuffer> buffer, SP<Aquamarine::CGBMAllocator> allocator, eTransform transform) :
    m_allocator(allocator), m_buffer(buffer), m_transform(transform) {
    ;
}

Vector2D CWaylandScreencopyFrame::size() {
    return Transform::transformedSize(m_buffer->size, m_transform);
}

SP<IRendererTexture> CWaylandScreencopyFrame::texture(eImageFitMode fitMode) {
    if (!g_renderer)
        return nullptr;

    return g_renderer->importTexture({.attrs = m_buffer->dmabuf(), .fitMode = fitMode, .transform = m_transform});
}
