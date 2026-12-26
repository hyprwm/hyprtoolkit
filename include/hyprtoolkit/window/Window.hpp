#pragma once

#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/signal/Signal.hpp>
#include <hyprutils/math/Vector2D.hpp>

#include <functional>

#include "../core/CoreMacros.hpp"
#include "../core/Input.hpp"
#include "../core/DragAndDrop.hpp"

namespace Hyprtoolkit {
    class IElement;
    class IWindow;
    class IOutput;
    struct SWindowCreationData;

    enum eWindowType : uint8_t {
        HT_WINDOW_TOPLEVEL     = 0,
        HT_WINDOW_POPUP        = 1,
        HT_WINDOW_LAYER        = 2,
        HT_WINDOW_LOCK_SURFACE = 3,
    };

    // matches xdg_toplevel resize edges; combine with bitwise or for corners
    enum eResizeEdge : uint32_t {
        HT_RESIZE_EDGE_NONE         = 0,
        HT_RESIZE_EDGE_TOP          = 1,
        HT_RESIZE_EDGE_BOTTOM       = 2,
        HT_RESIZE_EDGE_LEFT         = 4,
        HT_RESIZE_EDGE_TOP_LEFT     = 5,
        HT_RESIZE_EDGE_BOTTOM_LEFT  = 6,
        HT_RESIZE_EDGE_RIGHT        = 8,
        HT_RESIZE_EDGE_TOP_RIGHT    = 9,
        HT_RESIZE_EDGE_BOTTOM_RIGHT = 10,
    };

    // matches zwlr_layer_shell_v1.layer
    enum eLayer : uint32_t {
        HT_LAYER_BACKGROUND = 0,
        HT_LAYER_BOTTOM     = 1,
        HT_LAYER_TOP        = 2,
        HT_LAYER_OVERLAY    = 3,
    };

    // matches zwlr_layer_surface_v1.anchor; combine with bitwise or
    enum eLayerAnchor : uint32_t {
        HT_LAYER_ANCHOR_NONE   = 0,
        HT_LAYER_ANCHOR_TOP    = 1,
        HT_LAYER_ANCHOR_BOTTOM = 2,
        HT_LAYER_ANCHOR_LEFT   = 4,
        HT_LAYER_ANCHOR_RIGHT  = 8,
        HT_LAYER_ANCHOR_ALL    = 15,
    };

    // matches zwlr_layer_surface_v1.keyboard_interactivity
    enum eLayerKeyboard : uint32_t {
        HT_LAYER_KEYBOARD_NONE      = 0,
        HT_LAYER_KEYBOARD_EXCLUSIVE = 1,
        HT_LAYER_KEYBOARD_ON_DEMAND = 2,
    };

    class CWindowBuilder {
      public:
        ~CWindowBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CWindowBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CWindowBuilder>        type(eWindowType);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder>        appTitle(std::string&&);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder>        appClass(std::string&&);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder>        preferredSize(const Hyprutils::Math::Vector2D&);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder>        minSize(const Hyprutils::Math::Vector2D&);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder>        maxSize(const Hyprutils::Math::Vector2D&);

        // only for HT_WINDOW_TOPLEVEL: opt into edge-drag resize and resize cursors
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> resizable(bool);

        // only for HT_WINDOW_TOPLEVEL: window follows the root element's preferred
        // size whenever the layout changes. requires an AUTO-sized root element.
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> autosize(bool);

        // only for LAYER and LOCK_SURFACE
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> prefferedOutput(const Hyprutils::Memory::CSharedPointer<IOutput>& output);

        // only for HT_WINDOW_LAYER
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> marginTopLeft(const Hyprutils::Math::Vector2D&);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> marginBottomRight(const Hyprutils::Math::Vector2D&);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> layer(uint32_t);         // eLayer
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> anchor(uint32_t);        // eLayerAnchor
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> exclusiveEdge(uint32_t); // eLayerAnchor
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> exclusiveZone(int32_t);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> kbInteractive(uint32_t); // eLayerKeyboard

        // only for HT_WINDOW_TOPLEVEL: request a keyboard shortcuts inhibitor so the compositor does
        // not fire its global keybinds while this window is focused. useful for modal prompts.
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> inhibitShortcuts(bool);

        // only for HT_WINDOW_TOPLEVEL: ask the compositor to decorate the window (default true).
        // false requests client-side mode, which, as hyprtoolkit draws no decorations, means an undecorated window.
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> serverSideDecorations(bool);

        // required for HT_WINDOW_POPUP. For HT_WINDOW_TOPLEVEL, optional: it's a child of that one, e.g. a dialog
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> parent(const Hyprutils::Memory::CSharedPointer<IWindow>& parent);
        Hyprutils::Memory::CSharedPointer<CWindowBuilder> pos(const Hyprutils::Math::Vector2D&);

        Hyprutils::Memory::CSharedPointer<IWindow>        commence();

      private:
        Hyprutils::Memory::CWeakPointer<CWindowBuilder>        m_self;
        Hyprutils::Memory::CUniquePointer<SWindowCreationData> m_data;

        CWindowBuilder() = default;
    };

    class IWindow {
      public:
        virtual ~IWindow() = default;

        virtual Hyprutils::Math::Vector2D pixelSize() = 0;
        virtual float                     scale()     = 0;
        virtual void                      close()     = 0;
        virtual void                      open()      = 0;
        virtual Hyprutils::Math::Vector2D cursorPos() = 0;

        // request a new logical size. advisory only: the compositor has final
        // authority over xdg_toplevel size and may ignore, clamp, or override.
        // listen on m_events.resized for the size the compositor actually applied.
        // no-op for layer, lock, popup.
        virtual void setSize(const Hyprutils::Math::Vector2D& size) {}

        // hand off to the compositor for an interactive edge/corner resize.
        // must be called from a pointer-press handler so the latest button
        // serial is fresh. no-op for layer, lock, popup.
        virtual void startInteractiveResize(eResizeEdge edges) {}

        // sees key events before anything else. Return true to consume one: neither
        // m_events.keyboardKey nor the focused element will get it.
        virtual void setKeyFilter(std::function<bool(const Input::SKeyboardKeyEvent&)>&& fn) {}

        // change the window title. persists across close() / open().
        // no-op for layer, lock, popup.
        virtual void setTitle(const std::string& title) {}

        // ask the compositor to (un)fullscreen the window. advisory only.
        // persists across close() / open(). no-op for layer, lock, popup.
        virtual void setFullscreen(bool fullscreen) {}

        // keep the session from going idle, e.g. the screen from locking, while this window is visible.
        // persists across close() / open().
        virtual void setIdleInhibit(bool inhibit) {}

        // whether the compositor gave this window keyboard focus, e.g. it's the one the user is looking at.
        // false for embedded surfaces.
        virtual bool focused() {
            return false;
        }

        struct {
            // coordinates here are logical, meaning pixel size is this * scale()
            Hyprutils::Signal::CSignalT<Hyprutils::Math::Vector2D> resized;

            // user requested a close.
            Hyprutils::Signal::CSignalT<> closeRequest;

            // popup closed
            Hyprutils::Signal::CSignalT<> popupClosed;

            // layer closed
            Hyprutils::Signal::CSignalT<> layerClosed;

            // (global) key events
            Hyprutils::Signal::CSignalT<Input::SKeyboardKeyEvent> keyboardKey;

            // (global) mouse button events, whatever is under the cursor
            Hyprutils::Signal::CSignalT<Input::eMouseButton, bool> mouseButton;

            // (global) drag and drop over this window. These only watch, accepting is up to drop target elements.
            // to make the whole window a target, make the root element one. Drops come even if nothing accepted
            Hyprutils::Signal::CSignalT<SDragEvent> dragEnter;
            Hyprutils::Signal::CSignalT<SDragEvent> dragMotion;
            Hyprutils::Signal::CSignalT<>           dragLeave;
            Hyprutils::Signal::CSignalT<SDragEvent> drop;
        } m_events;

        Hyprutils::Memory::CSharedPointer<IElement> m_rootElement;

        HT_HIDDEN : IWindow() = default;
    };
};
