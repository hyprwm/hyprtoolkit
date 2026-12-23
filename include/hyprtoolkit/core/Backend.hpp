#pragma once

#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/Atomic.hpp>
#include <hyprutils/cli/Logger.hpp>
#include <aquamarine/backend/Null.hpp>
#include <aquamarine/backend/Backend.hpp>
#include <functional>
#include <expected>
#include <string>

#include "LogTypes.hpp"
#include "BackendServices.hpp"
#include "Idle.hpp"
#include "ForeignToplevel.hpp"
#include "Screencopy.hpp"
#include "SessionLock.hpp"
#include "../palette/Palette.hpp"

#include "CoreMacros.hpp"

namespace Hyprtoolkit {
    class IWindow;
    class IOutput;
    class CTimer;
    class CRepeatingTimer;
    class ISystemIconFactory;
    struct SWindowCreationData;

    class IBackend {
      public:
        virtual ~IBackend();

        using LogFn = std::function<void(eLogLevel, const std::string&)>;

        struct SBackendCreationData {
            explicit SBackendCreationData();

            Hyprutils::Memory::CSharedPointer<Hyprutils::CLI::CLoggerConnection> pLogConnection;
        };

        /*
            Create a backend.
            There can only be one backend per process: In case of another create(),
            it will fail.
        */
        static Hyprutils::Memory::CSharedPointer<IBackend> create();
        static Hyprutils::Memory::CSharedPointer<IBackend> createWithData(const SBackendCreationData& data);

        /*
            Destroy the backend.
            Backend will be destroyed once:
             - All refs YOU hold are dead
             - You call this fn
        */
        virtual void destroy() = 0;

        virtual void setLogFn(LogFn&& fn) = 0;

        /* These are non-owning. */
        virtual void addFd(int fd, std::function<void()>&& callback) = 0;
        virtual void removeFd(int fd)                                = 0;

        /*
            Get the system icon factory object,
            from which you can lookup icons.
        */
        virtual Hyprutils::Memory::CSharedPointer<ISystemIconFactory> systemIcons() = 0;

        /*
            Add a timer func. This will return a pointer, but the pointer doesn't need
            to be kept.
        */
        virtual Hyprutils::Memory::CAtomicSharedPointer<CTimer>
        addTimer(const TimerDuration& timeout, std::function<void(Hyprutils::Memory::CAtomicSharedPointer<CTimer> self, void* data)> cb_, void* data, bool force = false) = 0;
        Hyprutils::Memory::CAtomicSharedPointer<CTimer> addTimer(const TimerDuration& timeout, std::function<void()>&& fn);

        /*
            Add a timer func that's called every interval, until the timer is cancelled.
            Same as with addTimer, the pointer doesn't need to be kept.
        */
        Hyprutils::Memory::CSharedPointer<CRepeatingTimer> addRepeatingTimer(const TimerDuration& interval, std::function<void()>&& fn);

        /*
            Add an idle func. This fn will be executed as soon as possible, but
            after every pending event
        */
        virtual void addIdle(const std::function<void()>& fn) = 0;

        /*
            Enter the loop.
        */
        virtual void                                        enterLoop() = 0;

        virtual Hyprutils::Memory::CSharedPointer<CPalette> getPalette() = 0;

        /*
            Get currently registered outputs.
            Make sure you register the `removed` event to get rid of your reference once the output is removed.
        */
        virtual std::vector<Hyprutils::Memory::CSharedPointer<IOutput>> getOutputs() = 0;

        /*
            Create and lock the graphical session.
            It is required to call this before HT_WINDOW_LOCK_SURFACE can be used.
        */
        virtual std::expected<Hyprutils::Memory::CSharedPointer<ISessionLockState>, eSessionLockError> aquireSessionLock() = 0;

        /*
            Get the keyboard modifiers held right now, as a mask of Input::eKeyboardModifier.
            Useful for mouse input, e.g. a ctrl+click. Embedded backends report what the host
            told them with setModifiers().
        */
        virtual uint32_t currentModifiers() = 0;

        /*
            Get the clipboard. Null once the backend is destroyed.
            Reading waits for whoever copied, so not on every frame.
        */
        Hyprutils::Memory::CSharedPointer<IClipboard> clipboard();

        /*
            Create a session to capture an output with, e.g. for a screenshot.
            Nothing is captured until you call capture() on it. Keep the pointer, dropping it ends the session.
            Never supported by embedded backends.
        */
        std::expected<Hyprutils::Memory::CSharedPointer<IScreencopySession>, eScreencopyError> createScreencopySession(const Hyprutils::Memory::CSharedPointer<IOutput>& output,
                                                                                                                       const SScreencopyOptions& options = {});

        /*
            Get notified when the user has been idle for the timeout, and when they're back.
            Keep the pointer, dropping it stops the notifications.
            Never supported by embedded backends.
        */
        std::expected<Hyprutils::Memory::CSharedPointer<IIdleNotification>, eIdleError> createIdleNotification(const TimerDuration&            timeout,
                                                                                                               const SIdleNotificationOptions& options = {});

        /*
            Watch the windows of all apps, e.g. which one is focused.
            Keep the pointer, dropping it stops watching.
            Never supported by embedded backends.
        */
        std::expected<Hyprutils::Memory::CSharedPointer<IForeignToplevelWatcher>, eForeignToplevelError> createForeignToplevelWatcher();

        struct {
            /*
                Get notified when a new output was added.
            */
            Hyprutils::Signal::CSignalT<Hyprutils::Memory::CSharedPointer<IOutput>> outputAdded;

            /*
                The palette changed, e.g. because the user edited the config. Colors update on their own,
                this is for everything else. Call getPalette() again, the old one is stale.
                Never emitted by embedded backends.
            */
            Hyprutils::Signal::CSignalT<> paletteChanged;
        } m_events;

      protected:
        IBackend();
    };
};
