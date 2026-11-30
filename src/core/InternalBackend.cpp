#include "InternalBackend.hpp"

#include <hyprtoolkit/core/Timer.hpp>

#include "BackendContext.hpp"
#include "../helpers/Env.hpp"

#include <print>
#include <cstdio>

using namespace Hyprtoolkit;

IBackend::~IBackend() = default;
IBackend::IBackend()  = default;

ASP<CTimer> IBackend::addTimer(const TimerDuration& timeout, std::function<void()>&& fn) {
    return addTimer(timeout, [fn = std::move(fn)](ASP<CTimer>, void*) { fn(); }, nullptr);
}

SP<IClipboard> IBackend::clipboard() {
    if (!g_backendServices)
        return nullptr;

    return g_backendServices->clipboard;
}

SP<CRepeatingTimer> IBackend::addRepeatingTimer(const TimerDuration& interval, std::function<void()>&& fn) {
    auto timer    = SP<CRepeatingTimer>(new CRepeatingTimer(interval, std::move(fn)));
    timer->m_self = timer;
    timer->arm();
    return timer;
}
