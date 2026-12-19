#pragma once

#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/types/PointerShape.hpp>

#include "../helpers/DamageRing.hpp"
#include "../helpers/Memory.hpp"
#include "../core/Input.hpp"

#include "Window.hpp"

#include <chrono>

namespace Hyprtoolkit {

    class CRectangleElement;
    class CColumnLayoutElement;
    class CTextElement;
    class CTimer;

    struct SToolkitFocusLock {
        SToolkitFocusLock(SP<IElement> e, const Hyprutils::Math::Vector2D& coord);
        ~SToolkitFocusLock();

        WP<IElement> m_el;
    };

    class IToolkitWindow : public IWindow {
      public:
        IToolkitWindow()          = default;
        virtual ~IToolkitWindow() = default;

        /*
            Schedules a frame event as well.
            Takes logical coordinates (unscaled)
        */
        virtual void                      damage(Hyprutils::Math::CRegion&& rg);
        virtual void                      scheduleFrame();
        virtual void                      damageEntire();

        virtual Hyprutils::Math::Vector2D cursorPos();
        virtual void                      onPreRender();
        virtual void                      render() = 0;
        virtual void                      scheduleReposition(WP<IElement> e);

        virtual SP<IWindow>               openPopup(const SWindowCreationData& data) = 0;

        virtual void                      mouseEnter(const Hyprutils::Math::Vector2D& local);
        virtual void                      mouseMove(const Hyprutils::Math::Vector2D& local);
        virtual void                      mouseButton(const Input::eMouseButton button, bool state);
        virtual void                      mouseAxis(const Input::SAxisEvent& e);
        virtual void                      mouseLeave();

        virtual void                      dragEnter(SP<IDragOffer> offer, const Hyprutils::Math::Vector2D& local);
        virtual void                      dragMotion(const Hyprutils::Math::Vector2D& local);
        virtual void                      dragLeave();
        virtual void                      drop();
        void                              updateDropTarget(const Hyprutils::Math::Vector2D& coords);
        SP<IElement>                      dropTargetAt(const Hyprutils::Math::Vector2D& coords);
        virtual SP<IDragSource>           startDrag(SDragSourceData&& data);

        virtual void                      setKeyFilter(std::function<bool(const Input::SKeyboardKeyEvent&)>&& fn);
        virtual void                      keyboardKey(const Input::SKeyboardKeyEvent& e);
        virtual void                      unfocusKeyboard();
        virtual void                      setKeyboardFocus(SP<IElement>);

        virtual void                      updateFocus(const Hyprutils::Math::Vector2D& coords);
        virtual void                      setCursor(ePointerShape shape) = 0;
        void                              refreshCursor();

        virtual void                      setIMTo(const Hyprutils::Math::CBox& box, const std::string& str, size_t cursor);
        virtual void                      resetIM();

        virtual void                      openTooltip(const std::string& s, const Hyprutils::Math::Vector2D& pos);
        virtual void                      closeTooltip();
        void                              updateTooltipTarget(SP<IElement> el);

        // whether an element is in this window and not hidden
        bool reachable(const WP<IElement>& el) const;

        void trackClick(Input::eMouseButton button);

        void initElementIfNeeded(SP<IElement>);

        // Damage ring is in pixel coords
        CDamageRing               m_damageRing;
        bool                      m_needsFrame = true;
        WP<IToolkitWindow>        m_self;
        Hyprutils::Math::Vector2D m_mousePos;
        bool                      m_mouseIsDown = false;
        bool                      m_mouseInside = false;

        struct {
            Input::eMouseButton                   button = Input::MOUSE_BUTTON_UNKNOWN;
            WP<IElement>                          el;
            Hyprutils::Math::Vector2D             pos;
            std::chrono::steady_clock::time_point time;
            uint32_t                              count = 0;
        } m_lastClick;

        std::string                                          m_currentInput       = "";
        size_t                                               m_currentInputCursor = 0;

        SP<SToolkitFocusLock>                                m_mainHoverElement;
        std::vector<SP<SToolkitFocusLock>>                   m_hoveredElements;
        WP<IElement>                                         m_keyboardFocus;

        std::function<bool(const Input::SKeyboardKeyEvent&)> m_keyFilter;

        bool                                                 m_scheduledRender   = false;
        bool                                                 m_opaqueRegionDirty = true;
        std::function<ePointerShape()>                       m_pointerFn         = nullptr;

        std::vector<WP<IElement>>                            m_needsReposition;

        // the drag over this window, if any
        struct {
            SP<IDragOffer>            offer;
            WP<IElement>              target;
            Hyprutils::Math::Vector2D pos;
        } m_drag;

        struct {
            SP<IToolkitWindow>    tooltipPopup;
            SP<CRectangleElement> bg;
            SP<CTextElement>      text;
            ASP<CTimer>           hoverTooltipTimer;
            WP<IElement>          hoverElement;
        } m_tooltip;
    };
}
