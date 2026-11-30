#pragma once

#include <hyprutils/signal/Signal.hpp>
#include <hyprutils/math/Vector2D.hpp>

namespace Hyprtoolkit {
    enum eSessionLockError : uint8_t {
        LOCK_ERROR_PLATFORM_UNINITIALIZED,
        LOCK_ERROR_DENIED,
    };

    class ISessionLockState {
      public:
        virtual ~ISessionLockState() = default;
        virtual void unlock()        = 0;

        /* whether the session is locked, i.e. nothing but the lock surfaces is visible anymore. Only then is it safe to e.g. suspend */
        virtual bool locked() {
            return false;
        }

        struct {
            /* signals that we don't need to unlock anymore. It makes sense to exit upon recieving this */
            Hyprutils::Signal::CSignalT<> finished;

            /* signals that the session is locked now. Check locked() first, it might be already */
            Hyprutils::Signal::CSignalT<> locked;
        } m_events;
    };
}
