#pragma once

#include <hyprutils/signal/Signal.hpp>
#include <hyprutils/math/Vector2D.hpp>

namespace Hyprtoolkit {
    class IOutput {
      public:
        virtual ~IOutput()           = default;
        virtual uint32_t    handle() = 0;
        virtual std::string port()   = 0;
        virtual std::string desc()   = 0;
        virtual uint32_t    fps()    = 0;

        /* in pixels, the way it's rotated. Zero if it's not known */
        virtual Hyprutils::Math::Vector2D pixelSize() {
            return {};
        }

        struct {
            /* output removed */
            Hyprutils::Signal::CSignalT<> removed;
        } m_events;
    };
}
