#pragma once

#include <hyprtoolkit/window/Window.hpp>

#include <hyprutils/math/Vector2D.hpp>

#include <aquamarine/allocator/Swapchain.hpp>
#include <aquamarine/allocator/GBM.hpp>

#include "../helpers/Memory.hpp"
#include "ToolkitWindow.hpp"

#include <wayland.hpp>
#include <xdg-shell.hpp>
#include <fractional-scale-v1.hpp>
#include <viewporter.hpp>
#include <text-input-unstable-v3.hpp>
#include <linux-drm-syncobj-v1.hpp>
#include <keyboard-shortcuts-inhibit-unstable-v1.hpp>
#include <idle-inhibit-unstable-v1.hpp>
#include <xdg-decoration-unstable-v1.hpp>

#include <chrono>

namespace Hyprtoolkit {
    class CSyncTimeline;

    class CWaylandBuffer {
      public:
        CWaylandBuffer(SP<Aquamarine::IBuffer> buffer);
        ~CWaylandBuffer();
        bool              good();

        bool              m_pendingRelease = false;
        SP<CSyncTimeline> m_timeline;
        bool              m_firstTimeIgnoreSync = true;

        struct {
            SP<CCWlBuffer>                    buffer;
            SP<CCWpLinuxDrmSyncobjTimelineV1> syncTimeline;
        } m_waylandState;

        Hyprutils::Memory::CWeakPointer<Aquamarine::IBuffer> m_buffer;
    };

    class IWaylandWindow : public IToolkitWindow {
      public:
        virtual ~IWaylandWindow() = default;

        virtual Hyprutils::Math::Vector2D pixelSize();
        virtual float                     scale();
        virtual void                      render();
        virtual void                      setCursor(ePointerShape shape);
        virtual SP<IWindow>               openPopup(const SWindowCreationData& data);
        virtual void                      mouseMove(const Hyprutils::Math::Vector2D& local);
        virtual void                      mouseButton(const Input::eMouseButton button, bool state);
        virtual void                      mouseAxis(const Input::SAxisEvent& e);
        virtual void                      setIMTo(const Hyprutils::Math::CBox& box, const std::string& str, size_t cursor);
        virtual void                      resetIM();
        virtual void                      onPreRender();
        virtual SP<IDragSource>           startDrag(SDragSourceData&& data);
        virtual void                      setIdleInhibit(bool inhibit);
        virtual bool                      focused();
        void                              releaseWayland();

        // this, or one of its popups, nested ones too
        SP<IWaylandWindow>       windowForSurf(wl_proxy* proxy);

        std::vector<WP<IWindow>> m_popups;

      protected:
        // with one open, input only closes popups
        virtual bool blockedByPopups() const;

        virtual void onCallback();
        virtual void onScaleUpdate();
        virtual void configure(const Hyprutils::Math::Vector2D& size, uint32_t serial);
        virtual void resizeSwapchain(const Hyprutils::Math::Vector2D& pixelSize);

        void         prepareExplicit(SP<CWaylandBuffer>);
        void         submitExplicit(SP<CWaylandBuffer>);

        void         updateIdleInhibitor();

        float        m_fractionalScale = 1.0;

        bool         m_open                  = false;
        bool         m_ignoreNextButtonEvent = false;
        bool         m_inhibitIdle           = false;

        struct {
            SP<CCWlSurface>                         surface;
            SP<CCZwpKeyboardShortcutsInhibitorV1>   shortcutsInhibitor;
            SP<CCZwpIdleInhibitorV1>                idleInhibitor;
            SP<CCXdgSurface>                        xdgSurface;
            SP<CCXdgToplevel>                       xdgToplevel;
            SP<CCZxdgToplevelDecorationV1>          xdgDecoration;
            SP<CCWlCallback>                        frameCallback;
            SP<CCWpLinuxDrmSyncobjSurfaceV1>        syncobjSurf;

            std::array<SP<CWaylandBuffer>, 2>       wlBuffers;
            SP<Aquamarine::CSwapchain>              swapchain;
            size_t                                  bufIdx = 0;

            Hyprutils::Math::Vector2D               size;
            Hyprutils::Math::Vector2D               logicalSize;
            float                                   appliedScale = 1.F;
            SP<CCWpFractionalScaleV1>               fractional   = nullptr;
            SP<CCWpViewport>                        viewport     = nullptr;
            uint32_t                                serial       = 0;

            std::optional<Hyprutils::Math::CRegion> lastOpaqueRegion;
        } m_waylandState;

        std::chrono::steady_clock::time_point m_lastFrame = std::chrono::steady_clock::now();

        friend class CWaylandPlatform;
        friend class CWaylandPopup;
        friend class CWaylandWindow;
    };

}