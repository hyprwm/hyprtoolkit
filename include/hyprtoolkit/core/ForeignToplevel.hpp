#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/signal/Signal.hpp>

namespace Hyprtoolkit {
    enum eForeignToplevelError : uint8_t {
        /* the compositor can't do this, e.g. no wlr-foreign-toplevel-management */
        FOREIGN_TOPLEVEL_ERROR_UNSUPPORTED = 0,
    };

    /*
        A window of any app, as the compositor tells us about it.
    */
    class IForeignToplevel {
      public:
        virtual ~IForeignToplevel() = default;

        /* empty if the app didn't set them */
        virtual std::string_view appId() = 0;
        virtual std::string_view title() = 0;

        /* whether it's the focused window */
        virtual bool activated() = 0;

        struct {
            /* any of the above changed. Never before added */
            Hyprutils::Signal::CSignalT<> changed;

            /* the window is gone, it won't change anymore */
            Hyprutils::Signal::CSignalT<> closed;
        } m_events;

      protected:
        IForeignToplevel() = default;
    };

    /*
        Watches the windows of all apps. It only looks, it can't do anything to them.
    */
    class IForeignToplevelWatcher {
      public:
        virtual ~IForeignToplevelWatcher() = default;

        /* the open ones */
        virtual std::vector<Hyprutils::Memory::CSharedPointer<IForeignToplevel>> toplevels() = 0;

        struct {
            /* a window opened, or was there when the watcher was created. Its state is already known */
            Hyprutils::Signal::CSignalT<Hyprutils::Memory::CSharedPointer<IForeignToplevel>> added;
        } m_events;

      protected:
        IForeignToplevelWatcher() = default;
    };
}
