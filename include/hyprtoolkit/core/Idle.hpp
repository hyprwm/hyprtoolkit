#pragma once

#include <cstdint>

#include <hyprutils/signal/Signal.hpp>

namespace Hyprtoolkit {
    enum eIdleError : uint8_t {
        /* the compositor can't do this, e.g. no ext-idle-notify, or too old of a version for the options */
        IDLE_ERROR_UNSUPPORTED = 0,
    };

    struct SIdleNotificationOptions {
        /* only look at input, ignore idle inhibitors, e.g. a playing video */
        bool ignoreInhibitors = false;
    };

    /*
        Tracks whether the user has been idle for the timeout it was created with.
    */
    class IIdleNotification {
      public:
        virtual ~IIdleNotification() = default;

        /* whether the user is idle right now */
        virtual bool idle() = 0;

        struct {
            /* the user has been idle for the timeout */
            Hyprutils::Signal::CSignalT<> idled;

            /* the user is back after being idle */
            Hyprutils::Signal::CSignalT<> resumed;
        } m_events;

      protected:
        IIdleNotification() = default;
    };
}
