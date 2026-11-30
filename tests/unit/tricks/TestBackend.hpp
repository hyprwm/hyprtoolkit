#pragma once

#include <functional>
#include <vector>

#include <hyprtoolkit/core/Backend.hpp>

#include <helpers/Memory.hpp>

namespace Hyprtoolkit::Tests {

    // has no loop: timers and idles only run when asked to
    class CTestBackend final : public IBackend {
      public:
        void                     destroy() override;
        void                     setLogFn(LogFn&& fn) override;
        void                     addFd(int fd, std::function<void()>&& callback) override;
        void                     removeFd(int fd) override;
        SP<ISystemIconFactory>   systemIcons() override;
        ASP<CTimer>              addTimer(const TimerDuration& timeout, std::function<void(ASP<CTimer> self, void* data)> cb, void* data, bool force) override;
        void                     addIdle(const std::function<void()>& fn) override;
        void                     enterLoop() override;
        SP<CPalette>             getPalette() override;
        std::vector<SP<IOutput>> getOutputs() override;
        std::expected<SP<ISessionLockState>, eSessionLockError> aquireSessionLock() override;
        uint32_t                                                currentModifiers() override;

        void                                                    runIdles();
        void                                                    fireTimers(); // all of them, no matter the timeout

      private:
        std::vector<std::function<void()>> m_idles;
        std::vector<ASP<CTimer>>           m_timers;
    };
}
