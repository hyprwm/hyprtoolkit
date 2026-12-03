#pragma once

#include <chrono>

#include <hyprgraphics/resource/resources/ImageResource.hpp>
#include <hyprutils/signal/Signal.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    class IRendererTexture;
    class CTimer;

    // Plays an animated image into a texture. Frames only advance after being painted,
    // so it stops by itself when nothing shows it, and resumes on the next paint.
    class CAnimatedImage {
      public:
        ~CAnimatedImage();

        CAnimatedImage(const CAnimatedImage&) = delete;
        CAnimatedImage(CAnimatedImage&)       = delete;
        CAnimatedImage(CAnimatedImage&&)      = delete;

        // nullptr if the resource's image isn't animated
        static SP<CAnimatedImage> create(ASP<Hyprgraphics::CImageResource> resource, SP<IRendererTexture> tex);

        // call when the current frame was painted, arms the next one
        void painted();

        struct {
            Hyprutils::Signal::CSignalT<> frame;
        } m_events;

      private:
        CAnimatedImage(ASP<Hyprgraphics::CImageResource> resource, SP<IRendererTexture> tex);

        void                                  advance();

        WP<CAnimatedImage>                    m_self;

        ASP<Hyprgraphics::CImageResource>     m_resource; // holds the image, and keeps its data alive
        SP<IRendererTexture>                  m_tex;
        ASP<CTimer>                           m_timer;

        size_t                                m_frame = 0, m_loops = 0;
        std::chrono::milliseconds             m_duration{0}; // of the current frame
        std::chrono::steady_clock::time_point m_shownAt;
        bool                                  m_done = false;
    };
}
