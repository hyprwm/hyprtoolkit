#include "WaylandDataOffer.hpp"

#include <algorithm>
#include <bit>
#include <fcntl.h>
#include <unistd.h>

#include <hyprutils/memory/Casts.hpp>

#include "WaylandDragSource.hpp"

#include "../core/InternalBackend.hpp"
#include "../core/Logger.hpp"
#include "../core/platforms/WaylandPlatform.hpp"
#include "../helpers/PipeIO.hpp"

using namespace Hyprtoolkit;

constexpr uint32_t    ALL_ACTIONS = HT_DND_ACTION_COPY | HT_DND_ACTION_MOVE | HT_DND_ACTION_ASK;

SP<CWaylandDataOffer> CWaylandDataOffer::create(wl_proxy* offer) {
    auto self    = SP<CWaylandDataOffer>(new CWaylandDataOffer(offer));
    self->m_self = self;
    return self;
}

CWaylandDataOffer::CWaylandDataOffer(wl_proxy* offer) : m_offer(makeShared<CCWlDataOffer>(offer)) {
    m_offer->setOffer([this](CCWlDataOffer*, const char* mime) {
        if (mime)
            m_mimeTypes.emplace_back(mime);
    });

    m_offer->setSourceActions([this](CCWlDataOffer*, uint32_t actions) { m_sourceActions = actions & ALL_ACTIONS; });

    m_offer->setAction([this](CCWlDataOffer*, uint32_t action) {
        m_action = sc<eDndAction>(action & ALL_ACTIONS);
        m_events.actionChanged.emit(m_action);
    });
}

CWaylandDataOffer::~CWaylandDataOffer() {
    // the source waits for this, e.g. to delete what was moved
    if (m_offer && m_dropped && m_acceptedMime && hasActions() && (m_action == HT_DND_ACTION_COPY || m_action == HT_DND_ACTION_MOVE))
        m_offer->sendFinish();
}

bool CWaylandDataOffer::hasActions() const {
    return m_offer && m_offer->resource() && wl_proxy_get_version(m_offer->resource()) >= WL_DATA_OFFER_SET_ACTIONS_SINCE_VERSION;
}

const std::vector<std::string>& CWaylandDataOffer::mimeTypes() {
    return m_mimeTypes;
}

uint32_t CWaylandDataOffer::sourceActions() {
    return m_sourceActions;
}

eDndAction CWaylandDataOffer::action() {
    // before v3 an accepted drag is always a copy
    if (!hasActions())
        return m_acceptedMime ? HT_DND_ACTION_COPY : HT_DND_ACTION_NONE;

    return m_action;
}

void CWaylandDataOffer::accept(const std::optional<std::string>& mime) {
    if (!m_offer || !m_enterSerial || m_dropped)
        return;

    if (mime && !std::ranges::contains(m_mimeTypes, *mime)) {
        g_logger->log(HT_LOG_ERROR, "dnd: can't accept {}, the source doesn't offer it", *mime);
        return;
    }

    m_acceptedMime = mime;
    m_offer->sendAccept(*m_enterSerial, mime ? mime->c_str() : nullptr);

    // without any, nothing can be dropped
    if (mime && m_supportedActions == HT_DND_ACTION_NONE)
        setActions(HT_DND_ACTION_COPY, HT_DND_ACTION_COPY);
}

void CWaylandDataOffer::setActions(uint32_t supported, eDndAction preferred) {
    if (!m_offer || !m_enterSerial)
        return;

    // these would be protocol errors
    const bool VALID_PREFERRED = preferred == HT_DND_ACTION_NONE || (std::has_single_bit(sc<uint32_t>(preferred)) && (supported & preferred));
    if ((supported & ~ALL_ACTIONS) || !VALID_PREFERRED) {
        g_logger->log(HT_LOG_ERROR, "dnd: invalid actions {} with preferred {}", supported, sc<uint32_t>(preferred));
        return;
    }

    m_supportedActions = supported;

    if (hasActions())
        m_offer->sendSetActions(supported, preferred);
}

void CWaylandDataOffer::receive(const std::string& mime, std::function<void(std::optional<std::string>&&)>&& fn) {
    if (!m_offer) {
        fn(std::nullopt);
        return;
    }

    // there's one drag per seat, so this is ours. Through a pipe, we'd block writing what we wait to read
    if (const auto SOURCE = g_waylandPlatform ? g_waylandPlatform->m_dragSource : nullptr; m_enterSerial && SOURCE && SOURCE->offers(m_mimeTypes)) {
        auto data = std::ranges::contains(m_mimeTypes, mime) ? std::optional{SOURCE->m_data.provider(mime)} : std::nullopt;

        if (!g_backend) {
            fn(std::move(data));
            return;
        }

        // later, like it would be through the pipe
        g_backend->addIdle([self = m_self.lock(), fn = std::move(fn), data = std::move(data)]() mutable { fn(std::move(data)); });
        return;
    }

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) {
        g_logger->log(HT_LOG_ERROR, "dnd: couldn't create a pipe to receive {}", mime);
        fn(std::nullopt);
        return;
    }

    Hyprutils::OS::CFileDescriptor readEnd{fds[0]};
    Hyprutils::OS::CFileDescriptor writeEnd{fds[1]};

    // only on our end: the flag is shared with whoever gets the other one, and they might write blocking
    if (fcntl(readEnd.get(), F_SETFL, fcntl(readEnd.get(), F_GETFL) | O_NONBLOCK) != 0) {
        g_logger->log(HT_LOG_ERROR, "dnd: couldn't make the pipe for {} non-blocking", mime);
        fn(std::nullopt);
        return;
    }

    m_offer->sendReceive(mime.c_str(), writeEnd.get());

    // the source has its own now, ours would keep the pipe open forever
    writeEnd.reset();

    if (g_waylandPlatform)
        wl_display_flush(g_waylandPlatform->m_waylandState.display);

    // the source isn't told we're done before we have everything
    readAsync(std::move(readEnd), [self = m_self.lock(), fn = std::move(fn)](std::optional<std::string>&& data) { fn(std::move(data)); });
}

void CWaylandDataOffer::releaseWayland() {
    m_offer.reset();
}
