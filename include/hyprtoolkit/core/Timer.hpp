#pragma once

#include <chrono>
#include <functional>
#include <hyprutils/memory/Atomic.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/WeakPtr.hpp>

namespace Hyprtoolkit {
    class CTimer {
      public:
        CTimer(std::chrono::steady_clock::duration timeout, std::function<void(Hyprutils::Memory::CAtomicSharedPointer<CTimer> self, void* data)> cb_, void* data_, bool force);

        void  cancel();
        bool  passed();
        bool  canForceUpdate();
        void  updateTimeout(std::chrono::steady_clock::duration timeout);

        float leftMs();

        bool  cancelled();
        void  call(Hyprutils::Memory::CAtomicSharedPointer<CTimer> self);

      private:
        std::function<void(Hyprutils::Memory::CAtomicSharedPointer<CTimer> self, void* data)> m_cb;
        void*                                                                                 m_data = nullptr;
        std::chrono::steady_clock::time_point                                                 m_expires;
        bool                                                                                  m_wasCancelled     = false;
        bool                                                                                  m_allowForceUpdate = false;
    };

    // fires over and over until it's cancelled
    class CRepeatingTimer {
      public:
        void cancel();
        bool cancelled() const;

      private:
        CRepeatingTimer(std::chrono::steady_clock::duration interval, std::function<void()>&& fn);

        void                                             arm();
        void                                             fire();

        Hyprutils::Memory::CWeakPointer<CRepeatingTimer> m_self;
        Hyprutils::Memory::CAtomicSharedPointer<CTimer>  m_timer;
        std::chrono::steady_clock::duration              m_interval;
        std::function<void()>                            m_fn;
        bool                                             m_cancelled = false;

        friend class IBackend;
    };
}
