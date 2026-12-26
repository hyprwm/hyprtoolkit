#include "IWaylandWindow.hpp"
#include "WaylandPopup.hpp"

#include <hyprtoolkit/element/Null.hpp>

#include "../element/Element.hpp"
#include "../layout/Positioner.hpp"
#include "../core/platforms/WaylandPlatform.hpp"
#include "../core/InternalBackend.hpp"
#include "../core/BackendContext.hpp"
#include "../renderer/Renderer.hpp"
#include "../renderer/sync/SyncTimeline.hpp"
#include "../core/AnimationManager.hpp"

#include "../Macros.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

CWaylandBuffer::CWaylandBuffer(SP<Aquamarine::IBuffer> buffer) : m_buffer(buffer) {
    auto params = makeShared<CCZwpLinuxBufferParamsV1>(g_waylandPlatform->m_waylandState.dmabuf->sendCreateParams());

    if (!params) {
        g_logger->log(HT_LOG_ERROR, "WaylandBuffer: failed to query params");
        return;
    }

    auto attrs = buffer->dmabuf();

    for (int i = 0; i < attrs.planes; ++i) {
        params->sendAdd(attrs.fds.at(i), i, attrs.offsets.at(i), attrs.strides.at(i), attrs.modifier >> 32, attrs.modifier & 0xFFFFFFFF);
    }

    m_waylandState.buffer = makeShared<CCWlBuffer>(params->sendCreateImmed(attrs.size.x, attrs.size.y, attrs.format, (zwpLinuxBufferParamsV1Flags)0));

    m_waylandState.buffer->setRelease([this](CCWlBuffer* r) { m_pendingRelease = false; });

    params->sendDestroy();
}

CWaylandBuffer::~CWaylandBuffer() {
    if (m_timeline)
        m_timeline->signal(m_timeline->m_acquirePoint);

    if (m_waylandState.buffer && m_waylandState.buffer->resource())
        m_waylandState.buffer->sendDestroy();
}

bool CWaylandBuffer::good() {
    return m_waylandState.buffer && m_waylandState.buffer->resource();
}

void IWaylandWindow::onScaleUpdate() {
    configure(m_waylandState.logicalSize, m_waylandState.serial);
}

void IWaylandWindow::configure(const Vector2D& size, uint32_t serial) {
    if (size.x < 1 || size.y < 1)
        return;

    m_waylandState.logicalSize  = size;
    m_waylandState.appliedScale = m_fractionalScale;

    m_waylandState.size = (size * m_fractionalScale).floor();
    m_waylandState.viewport->sendSetDestination(m_waylandState.logicalSize.x, m_waylandState.logicalSize.y);
    m_waylandState.surface->sendSetBufferScale(1);

    resizeSwapchain(m_waylandState.size);
    damageEntire();

    // Keep the drawable extent fractional so pixel rounding cannot put borders outside the buffer.
    g_positioner->position(m_rootElement, {{}, m_waylandState.size / m_fractionalScale});
}

void IWaylandWindow::resizeSwapchain(const Vector2D& pixelSize) {
    m_damageRing.setSize(pixelSize);

    if (!m_waylandState.swapchain)
        m_waylandState.swapchain = Aquamarine::CSwapchain::create(g_waylandPlatform->m_allocator, g_waylandBackend->m_aqBackend->getImplementations().at(0));

    m_waylandState.swapchain->reconfigure(Aquamarine::SSwapchainOptions{
        .length = 2,
        .size   = pixelSize,
        .format = g_waylandPlatform->m_dmabufFormats.at(0).drmFormat,
    });

    for (size_t i = 0; i < m_waylandState.wlBuffers.size(); ++i) {
        // next() is null when the swapchain can't allocate (e.g. a software renderer with no dmabuf).
        // wrapping that in a CWaylandBuffer dereferences null; leave the slot empty instead, onPreRender
        // and render both already bail when a buffer is missing.
        auto buf = m_waylandState.swapchain->next(nullptr);
        if (!buf) {
            g_logger->log(HT_LOG_ERROR, "resizeSwapchain: swapchain could not allocate a buffer");
            m_waylandState.wlBuffers[i].reset();
            continue;
        }
        m_waylandState.wlBuffers[i] = makeShared<CWaylandBuffer>(buf);
    }
}

void IWaylandWindow::onPreRender() {
    IToolkitWindow::onPreRender();

    if (!m_waylandState.wlBuffers[0] || !m_waylandState.wlBuffers[1])
        return;

    if (!m_opaqueRegionDirty)
        return;
    m_opaqueRegionDirty = false;

    // collect opaque rects across the full element tree, not just direct children
    CRegion                                  rg;
    std::function<void(const SP<IElement>&)> walk = [&](const SP<IElement>& el) {
        for (const auto& ch : el->impl->visibleChildren()) {
            auto opaque = ch->opaqueBox();
            if (!opaque.empty()) {
                opaque.translate(ch->impl->position.pos());
                rg.add(opaque);
            }
            walk(ch);
        }
    };
    walk(m_rootElement);

    m_waylandState.lastOpaqueRegion = std::move(rg);

    if (!m_waylandState.lastOpaqueRegion->empty()) {
        auto region = makeShared<CCWlRegion>(g_waylandPlatform->m_waylandState.compositor->sendCreateRegion());
        m_waylandState.lastOpaqueRegion->forEachRect([&region](const pixman_box32_t rect) { region->sendAdd(rect.x1, rect.y1, rect.x2 - rect.x1, rect.y2 - rect.y1); });

        m_waylandState.surface->sendSetOpaqueRegion(region.get());
    } else
        m_waylandState.surface->sendSetOpaqueRegion(nullptr);
}

void IWaylandWindow::prepareExplicit(SP<CWaylandBuffer> buffer) {
    if (!g_renderer->explicitSyncSupported() || !g_waylandPlatform->m_waylandState.syncobj)
        return;

    if (!m_waylandState.syncobjSurf)
        m_waylandState.syncobjSurf = makeShared<CCWpLinuxDrmSyncobjSurfaceV1>(g_waylandPlatform->m_waylandState.syncobj->sendGetSurface(m_waylandState.surface->resource()));

    auto sync = g_renderer->exportSync(buffer->m_buffer.lock());

    if (!sync) {
        g_logger->log(HT_LOG_ERROR, "wayland: failed to export sync timeline in prepareExplicit");
        return;
    }

    if (!buffer->m_waylandState.syncTimeline) {
        buffer->m_waylandState.syncTimeline = makeShared<CCWpLinuxDrmSyncobjTimelineV1>(g_waylandPlatform->m_waylandState.syncobj->sendImportTimeline(sync->m_syncobjFD.get()));
        buffer->m_timeline                  = sync;
    }

    sync->m_acquirePoint = sync->m_releasePoint + 1;
}

void IWaylandWindow::submitExplicit(SP<CWaylandBuffer> buffer) {
    if (!m_waylandState.syncobjSurf)
        return;

    buffer->m_firstTimeIgnoreSync = false;

    auto sync = g_renderer->exportSync(buffer->m_buffer.lock());

    if (!sync || !buffer->m_waylandState.syncTimeline) {
        g_logger->log(HT_LOG_ERROR, "wayland: failed to export sync timeline in submitExplicit");

        // committing a buffer without points while this exists is a protocol error
        m_waylandState.syncobjSurf.reset();
        return;
    }

    sync->m_releasePoint = sync->m_acquirePoint + 1;

    TRACE(g_logger->log(HT_LOG_TRACE, "wayland: Submitting points acq: {}, rel: {} for ES", sync->m_acquirePoint, sync->m_releasePoint));

    m_waylandState.syncobjSurf->sendSetAcquirePoint(buffer->m_waylandState.syncTimeline.get(), sc<uint32_t>(sync->m_acquirePoint >> 32),
                                                    sc<uint32_t>(sync->m_acquirePoint & 0xFFFFFFFF));
    m_waylandState.syncobjSurf->sendSetReleasePoint(buffer->m_waylandState.syncTimeline.get(), sc<uint32_t>(sync->m_releasePoint >> 32),
                                                    sc<uint32_t>(sync->m_releasePoint & 0xFFFFFFFF));

    g_renderer->signalRenderPoint(sync);
}

void IWaylandWindow::render() {
    if (m_waylandState.frameCallback) {
        TRACE(g_logger->log(HT_LOG_TRACE, "wayland: skipping render, frame callback present"));
        return;
    }

    auto currentBuffer    = m_waylandState.wlBuffers[m_waylandState.bufIdx];
    m_waylandState.bufIdx = (m_waylandState.bufIdx + 1) % 2;

    // clear needsFrame BEFORE onPreRender, so any events during rendering will set it again
    m_needsFrame = false;

    onPreRender();

    if (!currentBuffer)
        return;

    g_renderer->beginRendering(m_self.lock(), currentBuffer->m_buffer.lock());

    prepareExplicit(currentBuffer);

    g_renderer->render(currentBuffer->m_firstTimeIgnoreSync);

    m_waylandState.frameCallback = makeShared<CCWlCallback>(m_waylandState.surface->sendFrame());
    m_waylandState.frameCallback->setDone([this](CCWlCallback* r, uint32_t frameTime) { onCallback(); });

    m_damageRing.getBufferDamage(DAMAGE_RING_PREVIOUS_LEN).forEachRect([this](const pixman_box32_t box) {
        m_waylandState.surface->sendDamageBuffer(box.x1, box.y1, box.x2 - box.x1, box.y2 - box.y1);
    });

    submitExplicit(currentBuffer);

    g_renderer->endRendering();

    m_waylandState.surface->sendAttach(currentBuffer->m_waylandState.buffer.get(), 0, 0);
    m_waylandState.surface->sendCommit();

    //

    // print frame time
    if (Env::isTrace()) {
        auto dur   = std::chrono::steady_clock::now() - m_lastFrame;
        auto durMs = std::chrono::duration_cast<std::chrono::microseconds>(dur).count() / 1000.F;
        g_logger->log(HT_LOG_TRACE, "wayland: last frame took {:.2f}ms, FPS: {:.2f}", durMs, 1000.F / durMs);
        m_lastFrame = std::chrono::steady_clock::now();
    }

    // check if we need another frame (either set during rendering or needed for animations)
    m_needsFrame = m_needsFrame || g_animationManager->shouldTickForNext();
}

void IWaylandWindow::onCallback() {
    m_waylandState.frameCallback.reset();

    if (m_needsFrame)
        render();
}

Hyprutils::Math::Vector2D IWaylandWindow::pixelSize() {
    return m_waylandState.size;
}

float IWaylandWindow::scale() {
    return m_fractionalScale;
}

void IWaylandWindow::setCursor(ePointerShape shape) {
    g_backendServices->cursor->setShape(0, shape);
}

SP<IWindow> IWaylandWindow::openPopup(const SWindowCreationData& data) {
    auto x    = makeShared<CWaylandPopup>(data, reinterpretPointerCast<IWaylandWindow>(m_self.lock()));
    x->m_self = x;
    m_popups.emplace_back(x);
    return x;
}

bool IWaylandWindow::focused() {
    return g_waylandPlatform && g_waylandPlatform->m_keyboardWindow.get() == this;
}

void IWaylandWindow::setIdleInhibit(bool inhibit) {
    m_inhibitIdle = inhibit;
    updateIdleInhibitor();
}

void IWaylandWindow::updateIdleInhibitor() {
    if (!m_inhibitIdle) {
        m_waylandState.idleInhibitor.reset();
        return;
    }

    if (m_waylandState.idleInhibitor || !m_waylandState.surface)
        return;

    if (!g_waylandPlatform->m_waylandState.idleInhibitMgr) {
        g_logger->log(HT_LOG_ERROR, "No idle inhibit support. Does your compositor support idle-inhibit?");
        return;
    }

    m_waylandState.idleInhibitor = makeShared<CCZwpIdleInhibitorV1>(g_waylandPlatform->m_waylandState.idleInhibitMgr->sendCreateInhibitor(m_waylandState.surface->resource()));
}

void IWaylandWindow::releaseWayland() {
    // popup close() erases itself from m_popups
    const auto popups = m_popups;
    for (const auto& p : popups) {
        if (const auto popup = reinterpretPointerCast<IWaylandWindow>(p.lock()))
            popup->releaseWayland();
    }

    close();

    // layers and lock surfaces keep their wl_surface across close() for a reopen
    m_waylandState = {};
}

SP<IWaylandWindow> IWaylandWindow::windowForSurf(wl_proxy* proxy) {
    if (m_waylandState.surface && m_waylandState.surface->resource() == proxy)
        return reinterpretPointerCast<IWaylandWindow>(m_self.lock());

    for (const auto& p : m_popups) {
        const auto popup = reinterpretPointerCast<IWaylandWindow>(p.lock());
        if (!popup)
            continue;

        if (const auto w = popup->windowForSurf(proxy))
            return w;
    }

    return nullptr;
}

bool IWaylandWindow::blockedByPopups() const {
    return !m_popups.empty();
}

void IWaylandWindow::mouseButton(const Input::eMouseButton button, bool state) {
    if (!blockedByPopups() || !state || m_ignoreNextButtonEvent) {
        m_ignoreNextButtonEvent = false;
        IToolkitWindow::mouseButton(button, state);
        return;
    }

    // popup close() erases itself from m_popups
    const auto popups = m_popups;
    for (const auto& p : popups) {
        if (p)
            p->close();
    }

    m_popups.clear();

    m_ignoreNextButtonEvent = true;
}

void IWaylandWindow::mouseMove(const Hyprutils::Math::Vector2D& local) {
    if (blockedByPopups())
        return;

    IToolkitWindow::mouseMove(local);
}

void IWaylandWindow::mouseAxis(const Input::SAxisEvent& e) {
    if (blockedByPopups())
        return;

    IToolkitWindow::mouseAxis(e);
}

SP<IDragSource> IWaylandWindow::startDrag(SDragSourceData&& data) {
    // the compositor needs the button or finger to be down, otherwise it might ignore us without telling
    if (!g_waylandPlatform || !m_waylandState.surface || !m_mouseIsDown)
        return nullptr;

    return g_waylandPlatform->startDrag(m_waylandState.surface, std::move(data));
}

void IWaylandWindow::setIMTo(const Hyprutils::Math::CBox& box, const std::string& str, size_t cursor) {
    g_backendServices->textInput->activate(0, box, str, cursor);

    m_currentInput       = str;
    m_currentInputCursor = cursor;
}

void IWaylandWindow::resetIM() {
    g_backendServices->textInput->deactivate(0);

    m_currentInput       = "";
    m_currentInputCursor = 0;
}
