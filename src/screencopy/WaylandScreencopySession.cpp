#include "WaylandScreencopySession.hpp"
#include "WaylandScreencopyFrame.hpp"
#include "ScreencopyFormat.hpp"

#include "../core/InternalBackend.hpp"
#include "../core/platforms/WaylandPlatform.hpp"
#include "../helpers/Transform.hpp"
#include "../renderer/Renderer.hpp"
#include "../window/IWaylandWindow.hpp"

#include <algorithm>
#include <cstring>

using namespace Hyprtoolkit;

SP<CWaylandScreencopySession> CWaylandScreencopySession::create(SP<CCExtImageCaptureSourceV1> source, SP<CCExtImageCopyCaptureSessionV1> session) {
    auto p    = SP<CWaylandScreencopySession>(new CWaylandScreencopySession(source, session));
    p->m_self = p;
    return p;
}

CWaylandScreencopySession::CWaylandScreencopySession(SP<CCExtImageCaptureSourceV1> source, SP<CCExtImageCopyCaptureSessionV1> session) : m_source(source), m_session(session) {
    initSession();
}

void CWaylandScreencopySession::initSession() {
    m_session->setBufferSize([this](CCExtImageCopyCaptureSessionV1* r, uint32_t width, uint32_t height) { m_pendingConstraints.size = {sc<double>(width), sc<double>(height)}; });

    m_session->setDmabufDevice([this](CCExtImageCopyCaptureSessionV1* r, wl_array* deviceArr) {
        dev_t device = 0;
        if (deviceArr->size != sizeof(device))
            return;

        memcpy(&device, deviceArr->data, sizeof(device));
        m_pendingConstraints.otherDevice = !g_waylandPlatform->isOurDevice(device);
    });

    m_session->setDmabufFormat([this](CCExtImageCopyCaptureSessionV1* r, uint32_t format, wl_array* modifiers) {
        std::vector<uint64_t> mods(modifiers->size / sizeof(uint64_t));
        if (!mods.empty())
            memcpy(mods.data(), modifiers->data, mods.size() * sizeof(uint64_t));

        m_pendingConstraints.formats.emplace_back(Aquamarine::SDRMFormat{.drmFormat = format, .modifiers = std::move(mods)});
    });

    m_session->setDone([this](CCExtImageCopyCaptureSessionV1* r) {
        m_constraints    = std::exchange(m_pendingConstraints, {});
        m_hasConstraints = true;

        if (m_requested && !m_frame)
            beginCapture();
    });

    m_session->setStopped([this](CCExtImageCopyCaptureSessionV1* r) { onStopped(); });
}

void CWaylandScreencopySession::initFrame() {
    m_frame->setTransform([this](CCExtImageCopyCaptureFrameV1* r, uint32_t transform) { m_transform = Transform::fromWayland(transform); });
    m_frame->setReady([this](CCExtImageCopyCaptureFrameV1* r) { onReady(); });
    m_frame->setFailed([this](CCExtImageCopyCaptureFrameV1* r, extImageCopyCaptureFrameV1FailureReason reason) { onFailed(reason); });
}

bool CWaylandScreencopySession::capture() {
    if (m_stopped)
        return false;

    if (m_requested)
        return true;

    m_requested = true;

    if (m_hasConstraints)
        beginCapture();

    return true;
}

void CWaylandScreencopySession::beginCapture() {
    m_buffer = allocateBuffer();

    if (!m_buffer) {
        // not from here, the app might be in capture()
        g_backend->addIdle([self = m_self] {
            const auto SELF = self.lock();
            if (!SELF || SELF->m_stopped)
                return;

            SELF->m_requested = false;
            SELF->m_events.failed.emit(SCREENCOPY_ERROR_UNSUPPORTED);
        });
        return;
    }

    m_wlBuffer  = makeShared<CWaylandBuffer>(m_buffer);
    m_transform = HYPRUTILS_TRANSFORM_NORMAL;
    m_frame     = makeShared<CCExtImageCopyCaptureFrameV1>(m_session->sendCreateFrame());
    initFrame();

    m_frame->sendAttachBuffer(m_wlBuffer->m_waylandState.buffer->resource());
    m_frame->sendDamageBuffer(0, 0, m_buffer->size.x, m_buffer->size.y);
    m_frame->sendCapture();
}

// TODO: recycle the buffers of dead frames, a live preview gets a new one every time
SP<Aquamarine::IBuffer> CWaylandScreencopySession::allocateBuffer() {
    if (m_constraints.otherDevice) {
        g_logger->log(HT_LOG_ERROR, "screencopy: the compositor wants buffers from another gpu, this is not supported");
        return nullptr;
    }

    const auto FORMAT = Screencopy::pickFormat(m_constraints.formats, [](uint32_t drmFormat) { return g_renderer->importableModifiers(drmFormat); });
    if (!FORMAT) {
        g_logger->log(HT_LOG_ERROR, "screencopy: no usable dmabuf format");
        return nullptr;
    }

    const auto BUFFER = g_waylandPlatform->allocateCaptureBuffer(m_constraints.size, *FORMAT);

    // the allocator can fall back to an implicit modifier. Passing one that wasn't offered can get us killed.
    if (!BUFFER || !std::ranges::contains(FORMAT->modifiers, BUFFER->dmabuf().modifier)) {
        g_logger->log(HT_LOG_ERROR, "screencopy: couldn't allocate a suitable buffer");
        return nullptr;
    }

    return BUFFER;
}

void CWaylandScreencopySession::onReady() {
    // handlers can drop the last ref. The frame proxy owns the closure we're called from, it has to live until the end.
    const auto SELF  = m_self.lock();
    const auto FRAME = std::exchange(m_frame, nullptr);

    // a session can only have one, and the app might want the next one
    FRAME->sendDestroy();

    const auto CAPTURED = makeShared<CWaylandScreencopyFrame>(std::exchange(m_buffer, nullptr), g_waylandPlatform->m_allocator, m_transform);
    m_wlBuffer.reset();
    m_requested = false;

    m_events.frame.emit(CAPTURED);
}

void CWaylandScreencopySession::onFailed(extImageCopyCaptureFrameV1FailureReason reason) {
    const auto SELF  = m_self.lock();
    const auto FRAME = std::exchange(m_frame, nullptr);

    FRAME->sendDestroy();
    m_wlBuffer.reset();
    m_buffer.reset();
    m_requested = false;

    if (reason == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_STOPPED) {
        onStopped();
        return;
    }

    m_events.failed.emit(SCREENCOPY_ERROR_FAILED);
}

void CWaylandScreencopySession::onStopped() {
    if (m_stopped)
        return;

    // same as in onReady()
    const auto SELF    = m_self.lock();
    const auto SESSION = m_session;

    releaseWayland();

    m_events.stopped.emit();
}

void CWaylandScreencopySession::releaseWayland() {
    m_stopped   = true;
    m_requested = false;

    m_frame.reset();
    m_wlBuffer.reset();
    m_buffer.reset();
    m_session.reset();
    m_source.reset();
}
