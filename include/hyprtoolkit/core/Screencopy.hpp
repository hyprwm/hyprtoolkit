#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Misc.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/os/FileDescriptor.hpp>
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

    struct SDMABUFPlane {
        Hyprutils::OS::CFileDescriptor fd;
        uint32_t                       offset = 0;
        uint32_t                       stride = 0;
    };

    /* Owns its fds, so it's valid for as long as you keep it. Don't write to it. */
    struct SDMABUF {
        /* of the buffer, i.e. not rotated */
        Hyprutils::Math::Vector2D size;

        /* DRM fourcc */
        uint32_t                  format   = 0;
        uint64_t                  modifier = 0;
        std::vector<SDMABUFPlane> planes;

        /* what was already applied to the contents, same as wl_surface.set_buffer_transform. Usually normal, but not guaranteed. */
        Hyprutils::Math::eTransform transform = Hyprutils::Math::HYPRUTILS_TRANSFORM_NORMAL;
    };

    /* R, G, B, A bytes (DRM_FORMAT_ABGR8888), top row first, without any padding */
    struct SPixelBuffer {
        Hyprutils::Math::Vector2D size;
        std::vector<uint8_t>      data;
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

        /* Get the frame as it is on the gpu. Cheap, nothing is copied. */
        virtual std::expected<SDMABUF, eScreencopyError> exportDMABUF() = 0;

        /*
            Copy the frame, or a region of it in pixels, to the cpu. The region is cut off at the edges of the frame,
            and it's an error if nothing is left of it.
            This waits for the gpu, so not on every frame.
        */
        virtual std::expected<SPixelBuffer, eScreencopyError> readPixels(const std::optional<Hyprutils::Math::CBox>& region = std::nullopt) = 0;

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
