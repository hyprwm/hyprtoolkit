#include "InternalBackend.hpp"

#include <hyprtoolkit/core/Timer.hpp>

#include "BackendContext.hpp"
#include "platforms/WaylandPlatform.hpp"
#include "../helpers/Clipboard.hpp"
#include "../helpers/Env.hpp"

#include <print>
#include <cstdio>

using namespace Hyprtoolkit;

IBackend::~IBackend() = default;
IBackend::IBackend()  = default;

ASP<CTimer> IBackend::addTimer(const TimerDuration& timeout, std::function<void()>&& fn) {
    return addTimer(timeout, [fn = std::move(fn)](ASP<CTimer>, void*) { fn(); }, nullptr);
}

void IClipboard::setData(std::vector<SClipboardOffer>&& offers) {
    if (const auto TEXT = Clipboard::textOf(offers); TEXT)
        setText(*TEXT);
}

std::vector<std::string> IClipboard::mimeTypes() {
    return Clipboard::textMimeTypes();
}

void IClipboard::receive(const std::string& mime, std::function<void(std::optional<std::string>&&)>&& fn) {
    Clipboard::deliver(std::move(fn), Clipboard::isText(mime) ? std::optional{getText()} : std::nullopt);
}

SP<IClipboard> IBackend::clipboard() {
    if (!g_backendServices)
        return nullptr;

    return g_backendServices->clipboard;
}

std::expected<SP<IScreencopySession>, eScreencopyError> IBackend::createScreencopySession(const SP<IOutput>& output, const SScreencopyOptions& options) {
    if (!g_waylandPlatform)
        return std::unexpected(SCREENCOPY_ERROR_UNSUPPORTED);

    return g_waylandPlatform->createScreencopySession(output, options);
}

std::expected<SP<IIdleNotification>, eIdleError> IBackend::createIdleNotification(const TimerDuration& timeout, const SIdleNotificationOptions& options) {
    if (!g_waylandPlatform)
        return std::unexpected(IDLE_ERROR_UNSUPPORTED);

    return g_waylandPlatform->createIdleNotification(timeout, options);
}

std::expected<SP<IForeignToplevelWatcher>, eForeignToplevelError> IBackend::createForeignToplevelWatcher() {
    if (!g_waylandPlatform)
        return std::unexpected(FOREIGN_TOPLEVEL_ERROR_UNSUPPORTED);

    return g_waylandPlatform->createForeignToplevelWatcher();
}

SP<CRepeatingTimer> IBackend::addRepeatingTimer(const TimerDuration& interval, std::function<void()>&& fn) {
    auto timer    = SP<CRepeatingTimer>(new CRepeatingTimer(interval, std::move(fn)));
    timer->m_self = timer;
    timer->arm();
    return timer;
}
