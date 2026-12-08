#include "WaylandDragSource.hpp"

#include <hyprutils/memory/Casts.hpp>
#include <hyprutils/os/FileDescriptor.hpp>

#include <sys/mman.h>
#include <unistd.h>

#include "../core/platforms/WaylandPlatform.hpp"
#include "../helpers/PipeIO.hpp"

using namespace Hyprtoolkit;

constexpr uint32_t     ALL_ACTIONS = HT_DND_ACTION_COPY | HT_DND_ACTION_MOVE | HT_DND_ACTION_ASK;

SP<CWaylandDragSource> CWaylandDragSource::create(SP<CCWlDataSource> source, SDragSourceData&& data) {
    auto self    = SP<CWaylandDragSource>(new CWaylandDragSource(std::move(source), std::move(data)));
    self->m_self = self;
    return self;
}

CWaylandDragSource::CWaylandDragSource(SP<CCWlDataSource> source, SDragSourceData&& data) : m_source(std::move(source)), m_data(std::move(data)) {
    for (const auto& mime : m_data.mimeTypes) {
        m_source->sendOffer(mime.c_str());
    }

    if (m_source->resource() && wl_proxy_get_version(m_source->resource()) >= WL_DATA_SOURCE_SET_ACTIONS_SINCE_VERSION)
        m_source->sendSetActions(m_data.actions & ALL_ACTIONS);

    m_source->setTarget([this](CCWlDataSource*, const char* mime) { m_events.targetChanged.emit(mime ? std::optional<std::string>{mime} : std::nullopt); });

    m_source->setSend([this](CCWlDataSource*, const char* mime, int32_t fd) {
        const Hyprutils::OS::CFileDescriptor FD{fd};
        writeAll(FD.get(), m_data.provider(mime ? mime : ""));
    });

    m_source->setAction([this](CCWlDataSource*, uint32_t action) {
        m_action = sc<eDndAction>(action & ALL_ACTIONS);
        m_events.actionChanged.emit(m_action);
    });

    m_source->setDndDropPerformed([this](CCWlDataSource*) { m_events.dropPerformed.emit(); });

    m_source->setDndFinished([this](CCWlDataSource*) {
        // the platform's ref might be the last one
        const auto SELF = m_self.lock();

        m_events.finished.emit(m_action);
        end();

        // destroys this closure, has to be last
        m_source.reset();
    });

    m_source->setCancelled([this](CCWlDataSource*) {
        const auto SELF = m_self.lock();

        m_events.cancelled.emit();
        end();

        // destroys this closure, has to be last
        m_source.reset();
    });
}

void CWaylandDragSource::cancel() {
    // destroying the source cancels the drag
    const auto SELF = m_self.lock();
    m_source.reset();
    end();
}

bool CWaylandDragSource::offers(const std::vector<std::string>& mimeTypes) const {
    return m_source && mimeTypes == m_data.mimeTypes;
}

SP<CCWlSurface> CWaylandDragSource::createIcon() {
    if (!m_data.icon || !g_waylandPlatform)
        return nullptr;

    const auto& ICON   = *m_data.icon;
    const auto& STATE  = g_waylandPlatform->m_waylandState;
    const auto  WIDTH  = sc<int>(ICON.size.x);
    const auto  HEIGHT = sc<int>(ICON.size.y);
    const auto  STRIDE = WIDTH * 4;
    const auto  BYTES  = sc<size_t>(STRIDE) * HEIGHT;

    if (WIDTH < 1 || HEIGHT < 1 || ICON.pixels.size() < BYTES || !STATE.shm || !STATE.compositor)
        return nullptr;

    const Hyprutils::OS::CFileDescriptor FD{memfd_create("hyprtoolkit-drag-icon", MFD_CLOEXEC)};
    if (!FD.isValid() || ftruncate(FD.get(), BYTES) != 0 || !writeAll(FD.get(), {rc<const char*>(ICON.pixels.data()), BYTES}))
        return nullptr;

    const auto POOL = makeShared<CCWlShmPool>(STATE.shm->sendCreatePool(FD.get(), BYTES));
    m_iconBuffer    = makeShared<CCWlBuffer>(POOL->sendCreateBuffer(0, WIDTH, HEIGHT, STRIDE, WL_SHM_FORMAT_ARGB8888));
    POOL->sendDestroy();

    m_iconSurface = makeShared<CCWlSurface>(STATE.compositor->sendCreateSurface());
    m_iconSurface->sendAttach(m_iconBuffer.get(), 0, 0);
    m_iconSurface->sendOffset(-sc<int>(ICON.hotspot.x), -sc<int>(ICON.hotspot.y));
    m_iconSurface->sendDamageBuffer(0, 0, WIDTH, HEIGHT);
    m_iconSurface->sendCommit();

    return m_iconSurface;
}

void CWaylandDragSource::end() {
    m_iconSurface.reset();
    m_iconBuffer.reset();

    if (g_waylandPlatform && g_waylandPlatform->m_dragSource == m_self)
        g_waylandPlatform->m_dragSource.reset();
}

void CWaylandDragSource::releaseWayland() {
    m_iconSurface.reset();
    m_iconBuffer.reset();
    m_source.reset();
}
