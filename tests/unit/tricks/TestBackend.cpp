#include "TestBackend.hpp"

#include <hyprtoolkit/core/Timer.hpp>

#include <utility>

using namespace Hyprtoolkit;
using namespace Hyprtoolkit::Tests;

void CTestBackend::destroy() {
    ;
}

void CTestBackend::setLogFn(LogFn&& fn) {
    ;
}

void CTestBackend::addFd(int fd, std::function<void()>&& callback) {
    ;
}

void CTestBackend::removeFd(int fd) {
    ;
}

SP<ISystemIconFactory> CTestBackend::systemIcons() {
    return nullptr;
}

ASP<CTimer> CTestBackend::addTimer(const TimerDuration& timeout, std::function<void(ASP<CTimer> self, void* data)> cb, void* data, bool force) {
    return m_timers.emplace_back(makeAtomicShared<CTimer>(timeout, std::move(cb), data, force));
}

void CTestBackend::addIdle(const std::function<void()>& fn) {
    m_idles.emplace_back(fn);
}

void CTestBackend::enterLoop() {
    ;
}

SP<CPalette> CTestBackend::getPalette() {
    return nullptr;
}

std::vector<SP<IOutput>> CTestBackend::getOutputs() {
    return {};
}

std::expected<SP<ISessionLockState>, eSessionLockError> CTestBackend::aquireSessionLock() {
    return std::unexpected(LOCK_ERROR_PLATFORM_UNINITIALIZED);
}

uint32_t CTestBackend::currentModifiers() {
    return 0;
}

void CTestBackend::runIdles() {
    for (const auto& fn : std::exchange(m_idles, {})) {
        fn();
    }
}

void CTestBackend::fireTimers() {
    for (const auto& timer : std::exchange(m_timers, {})) {
        if (!timer->cancelled())
            timer->call(timer);
    }
}
