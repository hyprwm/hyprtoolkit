#include "AnimatedImage.hpp"

#include <hyprtoolkit/core/Timer.hpp>

#include "../core/InternalBackend.hpp"
#include "../core/Logger.hpp"
#include "../renderer/Renderer.hpp"

using namespace Hyprtoolkit;

SP<CAnimatedImage> CAnimatedImage::create(ASP<Hyprgraphics::CImageResource> resource, SP<IRendererTexture> tex) {
    const auto IMAGE = resource ? resource->image() : nullptr;
    if (!IMAGE || IMAGE->frameCount() <= 1 || !tex)
        return nullptr;

    // the texture already holds the first frame, we only need its duration
    const auto FIRST = IMAGE->frame(0);
    if (!FIRST) {
        g_logger->log(HT_LOG_ERROR, "CAnimatedImage: failed decoding the first frame: {}", FIRST.error());
        return nullptr;
    }

    auto p        = SP<CAnimatedImage>(new CAnimatedImage(resource, tex));
    p->m_self     = p;
    p->m_duration = FIRST->duration;
    return p;
}

CAnimatedImage::CAnimatedImage(ASP<Hyprgraphics::CImageResource> resource, SP<IRendererTexture> tex) :
    m_resource(resource), m_tex(tex), m_shownAt(std::chrono::steady_clock::now()) {
    ;
}

CAnimatedImage::~CAnimatedImage() {
    if (m_timer)
        m_timer->cancel();
}

void CAnimatedImage::painted() {
    if (m_done || m_timer || !g_backend)
        return;

    const auto IMAGE = m_resource->image();

    // loopCount() of 0 means forever
    const bool LAST_LOOP = IMAGE->loopCount() != 0 && m_loops + 1 >= IMAGE->loopCount();
    if (LAST_LOOP && m_frame + 1 == IMAGE->frameCount()) {
        m_done = true;
        return;
    }

    // count the time it was already shown, if we were paused this is likely 0
    const auto LEFT = std::max<std::chrono::steady_clock::duration>(m_duration - (std::chrono::steady_clock::now() - m_shownAt), std::chrono::steady_clock::duration::zero());

    m_timer = g_backend->addTimer(LEFT, [self = m_self] {
        if (const auto LOCKED = self.lock())
            LOCKED->advance();
    });
}

void CAnimatedImage::advance() {
    m_timer.reset();

    const auto IMAGE = m_resource->image();
    const auto FRAME = IMAGE->nextFrame();
    if (!FRAME || !FRAME->surface) {
        g_logger->log(HT_LOG_ERROR, "CAnimatedImage: failed decoding a frame, stopping: {}", FRAME ? "no surface" : FRAME.error());
        m_done = true;
        return;
    }

    m_frame = (m_frame + 1) % IMAGE->frameCount();
    if (m_frame == 0)
        m_loops++;

    g_renderer->updateTexture(m_tex, *FRAME->surface, CBox{{}, FRAME->surface->size()});

    m_duration = FRAME->duration;
    m_shownAt  = std::chrono::steady_clock::now();

    m_events.frame.emit();
}
