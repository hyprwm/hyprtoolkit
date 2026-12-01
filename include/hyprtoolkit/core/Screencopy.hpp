#pragma once

#include <cstdint>

#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/signal/Signal.hpp>

namespace Hyprtoolkit {
    enum eScreencopyError : uint8_t {
        /* the compositor or the gpu can't do this, trying again won't help */
        SCREENCOPY_ERROR_UNSUPPORTED = 0,
        /* it didn't work this time */
        SCREENCOPY_ERROR_FAILED,
    };

    struct SScreencopyOptions {
        /* draw the cursor onto the frames */
        bool cursor = false;
    };

    /*
        A captured frame. Never changes, and doesn't need the session it came from.
        Can be used to create an ImageElement.
    */
    class IScreencopyFrame {
      public:
        virtual ~IScreencopyFrame() = default;

        /* in pixels, the way the output is rotated */
        virtual Hyprutils::Math::Vector2D size() = 0;

      protected:
        IScreencopyFrame() = default;
    };

    /*
        Captures an output, for as long as it's kept.
    */
    class IScreencopySession {
      public:
        virtual ~IScreencopySession() = default;

        /*
            Request a frame. Does nothing if there is one on its way already.
            This can take a while, e.g. if the compositor asks the user for permission first.

            Only the first frame of a session comes right away, the next ones wait until something changes
            on the output. For a screenshot, use a new session.

            Returns false if the session is stopped.
        */
        virtual bool capture() = 0;

        struct {
            /* the requested frame is here */
            Hyprutils::Signal::CSignalT<Hyprutils::Memory::CSharedPointer<IScreencopyFrame>> frame;

            /* the requested frame couldn't be captured. Request another one to retry. */
            Hyprutils::Signal::CSignalT<eScreencopyError> failed;

            /* there won't be any more frames, e.g. because the output is gone */
            Hyprutils::Signal::CSignalT<> stopped;
        } m_events;

      protected:
        IScreencopySession() = default;
    };
}
