#include "WaylandForeignToplevel.hpp"

#include <algorithm>
#include <span>

using namespace Hyprtoolkit;

CWaylandForeignToplevel::CWaylandForeignToplevel(SP<CCZwlrForeignToplevelHandleV1> handle, Callback&& known, Callback&& gone) :
    m_handle(handle), m_onKnown(std::move(known)), m_onGone(std::move(gone)) {
    m_handle->setTitle([this](CCZwlrForeignToplevelHandleV1* r, const char* title) { m_pending.title = title ? title : ""; });
    m_handle->setAppId([this](CCZwlrForeignToplevelHandleV1* r, const char* appId) { m_pending.appId = appId ? appId : ""; });

    m_handle->setState([this](CCZwlrForeignToplevelHandleV1* r, wl_array* state) {
        const auto STATES   = std::span{sc<const uint32_t*>(state->data), state->size / sizeof(uint32_t)};
        m_pending.activated = std::ranges::contains(STATES, sc<uint32_t>(ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED));
    });

    // handlers can drop the last ref. The proxy owns the closure we're called from, it has to live until the end.
    m_handle->setDone([this](CCZwlrForeignToplevelHandleV1* r) {
        const auto HANDLE = m_handle;

        m_current = m_pending;

        if (m_known) {
            m_events.changed.emit();
            return;
        }

        m_known = true;
        m_onKnown(this);
    });

    m_handle->setClosed([this](CCZwlrForeignToplevelHandleV1* r) {
        const auto HANDLE = m_handle;

        if (m_known)
            m_events.closed.emit();

        // it can destroy us, and with us what's being called
        const auto GONE = m_onGone;
        GONE(this);
    });
}

std::string_view CWaylandForeignToplevel::appId() {
    return m_current.appId;
}

std::string_view CWaylandForeignToplevel::title() {
    return m_current.title;
}

bool CWaylandForeignToplevel::activated() {
    return m_current.activated;
}

bool CWaylandForeignToplevel::known() const {
    return m_known;
}

void CWaylandForeignToplevel::releaseWayland() {
    m_handle.reset();
}

CWaylandForeignToplevelWatcher::CWaylandForeignToplevelWatcher(SP<CCZwlrForeignToplevelManagerV1> manager) : m_manager(manager) {
    m_manager->setToplevel([this](CCZwlrForeignToplevelManagerV1* r, wl_proxy* handle) { onToplevel(handle); });
    m_manager->setFinished([this](CCZwlrForeignToplevelManagerV1* r) { onFinished(); });
}

CWaylandForeignToplevelWatcher::~CWaylandForeignToplevelWatcher() {
    // otherwise it keeps on telling us about everything
    if (m_manager)
        m_manager->sendStop();
}

std::vector<SP<IForeignToplevel>> CWaylandForeignToplevelWatcher::toplevels() {
    std::vector<SP<IForeignToplevel>> known;

    for (const auto& t : m_toplevels) {
        if (t->known())
            known.emplace_back(t);
    }

    return known;
}

void CWaylandForeignToplevelWatcher::onToplevel(wl_proxy* handle) {
    const auto FIND = [this](CWaylandForeignToplevel* toplevel) { return std::ranges::find_if(m_toplevels, [toplevel](const auto& t) { return t.get() == toplevel; }); };

    m_toplevels.emplace_back(makeShared<CWaylandForeignToplevel>(
        makeShared<CCZwlrForeignToplevelHandleV1>(handle),
        [this, FIND](CWaylandForeignToplevel* toplevel) {
            if (const auto IT = FIND(toplevel); IT != m_toplevels.end())
                m_events.added.emit(SP<IForeignToplevel>{*IT});
        },
        [this, FIND](CWaylandForeignToplevel* toplevel) {
            if (const auto IT = FIND(toplevel); IT != m_toplevels.end())
                m_toplevels.erase(IT);
        }));
}

void CWaylandForeignToplevelWatcher::onFinished() {
    const auto MANAGER = m_manager;

    for (const auto& t : m_toplevels) {
        if (t->known())
            t->m_events.closed.emit();
    }

    m_toplevels.clear();
    m_manager.reset();
}

void CWaylandForeignToplevelWatcher::releaseWayland() {
    for (const auto& t : m_toplevels) {
        t->releaseWayland();
    }

    m_manager.reset();
}
