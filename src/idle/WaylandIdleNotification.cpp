#include "WaylandIdleNotification.hpp"

using namespace Hyprtoolkit;

CWaylandIdleNotification::CWaylandIdleNotification(SP<CCExtIdleNotificationV1> notification) : m_notification(notification) {
    // handlers can drop the last ref. The proxy owns the closure we're called from, it has to live until the end.
    m_notification->setIdled([this](CCExtIdleNotificationV1* r) {
        const auto NOTIFICATION = m_notification;

        m_idle = true;
        m_events.idled.emit();
    });

    m_notification->setResumed([this](CCExtIdleNotificationV1* r) {
        const auto NOTIFICATION = m_notification;

        m_idle = false;
        m_events.resumed.emit();
    });
}

bool CWaylandIdleNotification::idle() {
    return m_idle;
}

void CWaylandIdleNotification::releaseWayland() {
    m_notification.reset();
}
