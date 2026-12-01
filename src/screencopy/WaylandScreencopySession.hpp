#pragma once

#include <hyprtoolkit/core/Screencopy.hpp>

#include <aquamarine/backend/Misc.hpp>
#include <aquamarine/buffer/Buffer.hpp>
#include <hyprutils/math/Misc.hpp>

#include <ext-image-capture-source-v1.hpp>
#include <ext-image-copy-capture-v1.hpp>

#include <vector>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    class CWaylandBuffer;

    class CWaylandScreencopySession : public IScreencopySession {
      public:
        static SP<CWaylandScreencopySession> create(SP<CCExtImageCaptureSourceV1> source, SP<CCExtImageCopyCaptureSessionV1> session);
        virtual ~CWaylandScreencopySession() = default;

        virtual bool capture();

        void         releaseWayland();

      private:
        CWaylandScreencopySession(SP<CCExtImageCaptureSourceV1> source, SP<CCExtImageCopyCaptureSessionV1> session);

        struct SConstraints {
            Hyprutils::Math::Vector2D           size;
            std::vector<Aquamarine::SDRMFormat> formats;
            bool                                otherDevice = false;
        };

        void                               initSession();
        void                               initFrame();
        void                               beginCapture();
        SP<Aquamarine::IBuffer>            allocateBuffer();
        void                               onReady();
        void                               onFailed(extImageCopyCaptureFrameV1FailureReason reason);
        void                               onStopped();

        WP<CWaylandScreencopySession>      m_self;

        SP<CCExtImageCaptureSourceV1>      m_source;
        SP<CCExtImageCopyCaptureSessionV1> m_session;
        SP<CCExtImageCopyCaptureFrameV1>   m_frame;

        SP<CWaylandBuffer>                 m_wlBuffer;
        SP<Aquamarine::IBuffer>            m_buffer;
        Hyprutils::Math::eTransform        m_transform = Hyprutils::Math::HYPRUTILS_TRANSFORM_NORMAL;

        SConstraints                       m_constraints, m_pendingConstraints;
        bool                               m_hasConstraints = false;
        bool                               m_requested      = false; // a frame was asked for and isn't here yet
        bool                               m_stopped        = false;
    };
}
