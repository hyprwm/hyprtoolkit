#pragma once

#include <hyprtoolkit/core/Idle.hpp>

#include <ext-idle-notify-v1.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    class CWaylandIdleNotification : public IIdleNotification {
      public:
        CWaylandIdleNotification(SP<CCExtIdleNotificationV1> notification);
        virtual ~CWaylandIdleNotification() = default;

        virtual bool idle();

        void         releaseWayland();

      private:
        SP<CCExtIdleNotificationV1> m_notification;
        bool                        m_idle = false;
    };
}
