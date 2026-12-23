#pragma once

#include <hyprtoolkit/core/ForeignToplevel.hpp>

#include <wlr-foreign-toplevel-management-unstable-v1.hpp>

#include "../helpers/Memory.hpp"

#include <functional>
#include <string>

namespace Hyprtoolkit {
    class CWaylandForeignToplevel : public IForeignToplevel {
      public:
        using Callback = std::function<void(CWaylandForeignToplevel*)>;

        // known is called on the first done, when the state is whole. gone when it's closed, known or not, and can destroy it
        CWaylandForeignToplevel(SP<CCZwlrForeignToplevelHandleV1> handle, Callback&& known, Callback&& gone);
        virtual ~CWaylandForeignToplevel() = default;

        virtual std::string_view appId();
        virtual std::string_view title();
        virtual bool             activated();

        bool                     known() const;
        void                     releaseWayland();

      private:
        struct SState {
            std::string appId;
            std::string title;
            bool        activated = false;
        };

        SP<CCZwlrForeignToplevelHandleV1> m_handle;

        // events are applied together on done
        SState   m_current, m_pending;
        bool     m_known = false;

        Callback m_onKnown, m_onGone;
    };

    class CWaylandForeignToplevelWatcher : public IForeignToplevelWatcher {
      public:
        CWaylandForeignToplevelWatcher(SP<CCZwlrForeignToplevelManagerV1> manager);
        virtual ~CWaylandForeignToplevelWatcher();

        virtual std::vector<SP<IForeignToplevel>> toplevels();

        void                                      releaseWayland();

      private:
        void                               onToplevel(wl_proxy* handle);
        void                               onFinished();

        SP<CCZwlrForeignToplevelManagerV1> m_manager;

        // with the ones that aren't known yet
        std::vector<SP<CWaylandForeignToplevel>> m_toplevels;
    };
}
