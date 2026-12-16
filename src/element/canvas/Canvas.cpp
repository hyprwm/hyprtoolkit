#include "Canvas.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../renderer/RendererTexture.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../core/InternalBackend.hpp"
#include "../Element.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

SP<CCanvasElement> CCanvasElement::create(const SCanvasData& data) {
    auto p          = SP<CCanvasElement>(new CCanvasElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    return p;
}

CCanvasElement::CCanvasElement(const SCanvasData& data) : IElement(), m_impl(makeUnique<SCanvasImpl>()) {
    m_impl->data = data;
}

void CCanvasElement::paint() {
    if (!updateSurface())
        return;

    drawPending();

    if (!m_impl->tex)
        return;

    g_renderer->renderTexture({
        .box     = impl->position,
        .texture = m_impl->tex,
    });
}

// false if there is nothing to draw to
bool CCanvasElement::updateSurface() {
    const float SCALE = impl->window ? impl->window->scale() : 1.F;

    // same as what the renderer does, so that it's not resampled
    const auto SIZE = impl->position.copy().scale(SCALE).round().size();

    if (m_impl->buffer && m_impl->buffer->size() == SIZE && m_impl->scale == SCALE)
        return true;

    m_impl->buffer.reset();
    m_impl->tex.reset();
    m_impl->scale = SCALE;

    if (SIZE.x < 1 || SIZE.y < 1)
        return false;

    auto buffer = CPixelBuffer::create(SIZE);
    if (!buffer) {
        g_logger->log(HT_LOG_ERROR, "Canvas: couldn't create a buffer with a size of {}: {}", SIZE, buffer.error());
        return false;
    }

    m_impl->buffer  = *buffer;
    m_impl->pending = CBox{{}, SIZE};
    return true;
}

void CCanvasElement::drawPending() {
    m_impl->pending.intersect(CBox{{}, m_impl->buffer->size()});

    if (m_impl->pending.empty())
        return;

    constexpr size_t BYTES_PER_PIXEL = 4;

    const auto       PENDING = std::exchange(m_impl->pending, {});
    auto&            buffer  = *m_impl->buffer;

    PENDING.forEachRect([this, &buffer](const auto& rect) {
        const CBox REGION = {sc<double>(rect.x1), sc<double>(rect.y1), sc<double>(rect.x2 - rect.x1), sc<double>(rect.y2 - rect.y1)};

        for (size_t y = rect.y1; y < sc<size_t>(rect.y2); ++y) {
            std::ranges::fill(buffer.data().subspan((y * buffer.stride()) + (rect.x1 * BYTES_PER_PIXEL), REGION.w * BYTES_PER_PIXEL), 0);
        }

        if (m_impl->data.draw)
            m_impl->data.draw(buffer, {.region = REGION, .scale = m_impl->scale});
    });

    if (m_impl->tex) {
        g_renderer->updateTexture(m_impl->tex, buffer, PENDING);
        return;
    }

    m_impl->tex = g_renderer->createTexture(buffer);
    if (!m_impl->tex)
        g_logger->log(HT_LOG_ERROR, "Canvas: couldn't create a texture with a size of {}", buffer.size());
}

void CCanvasElement::redraw() {
    redraw({{}, impl->position.size()});
}

void CCanvasElement::redraw(const CBox& region) {
    // whole pixels, with some space for antialiasing
    const auto PIXELS = region.copy().scale(m_impl->scale).expand(1);
    const auto MIN    = PIXELS.pos().floor();
    const auto MAX    = Vector2D{std::ceil(PIXELS.x + PIXELS.w), std::ceil(PIXELS.y + PIXELS.h)};
    m_impl->pending.add(CBox{MIN, MAX - MIN});

    if (!impl->window)
        return;

    if (impl->geometryAnimated)
        impl->damagePresentation();
    else
        impl->window->damage(region.copy().translate(impl->position.pos()).expand(2).intersection(impl->position.copy().expand(2)));
}

SP<CCanvasBuilder> CCanvasElement::rebuild() {
    auto p       = SP<CCanvasBuilder>(new CCanvasBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<SCanvasData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CCanvasElement::replaceData(const SCanvasData& data) {
    m_impl->data = data;

    redraw();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CCanvasElement::reposition(const CBox& box, const Vector2D& maxSize) {
    IElement::reposition(box);

    g_positioner->positionChildren(impl->self.lock());
}

void CCanvasElement::recheckColor() {
    redraw();
}

Vector2D CCanvasElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CCanvasElement::preferredSize(const Vector2D& parent, bool grow) {
    return impl->getPreferredSizeGeneric(m_impl->data.size, parent, grow);
}

std::optional<Vector2D> CCanvasElement::minimumSize(const Vector2D& parent) {
    auto s = m_impl->data.size.calculate(parent, false);
    if (s.x != -1 && s.y != -1)
        return s;
    return Vector2D{0, 0};
}

std::optional<Vector2D> CCanvasElement::maximumSize(const Vector2D& parent) {
    auto s = m_impl->data.size.calculate(parent);
    if (s.x != -1 && s.y != -1)
        return s;
    return std::nullopt;
}

bool CCanvasElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
