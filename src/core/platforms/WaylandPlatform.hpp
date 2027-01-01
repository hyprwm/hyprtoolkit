#pragma once

#include <hyprtoolkit/types/PointerShape.hpp>
#include <hyprtoolkit/core/BackendServices.hpp>
#include <hyprtoolkit/core/Input.hpp>
#include <hyprtoolkit/core/Timer.hpp>
#include <hyprtoolkit/core/Idle.hpp>
#include <hyprtoolkit/core/ForeignToplevel.hpp>
#include <hyprtoolkit/core/Screencopy.hpp>
#include <hyprtoolkit/core/SessionLock.hpp>

#include "../../helpers/Memory.hpp"

#include <expected>
#include <vector>
#include <functional>

#include <sys/types.h>

#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>

#include <wayland-client.h>

#include <wayland.hpp>
#include <xdg-shell.hpp>
#include <xdg-output-unstable-v1.hpp>
#include <linux-dmabuf-v1.hpp>
#include <fractional-scale-v1.hpp>
#include <viewporter.hpp>
#include <cursor-shape-v1.hpp>
#include <text-input-unstable-v3.hpp>
#include <wlr-layer-shell-unstable-v1.hpp>
#include <linux-drm-syncobj-v1.hpp>
#include <ext-session-lock-v1.hpp>
#include <keyboard-shortcuts-inhibit-unstable-v1.hpp>
#include <xdg-decoration-unstable-v1.hpp>
#include <ext-image-capture-source-v1.hpp>
#include <ext-image-copy-capture-v1.hpp>
#include <ext-idle-notify-v1.hpp>
#include <idle-inhibit-unstable-v1.hpp>
#include <wlr-foreign-toplevel-management-unstable-v1.hpp>

#include <aquamarine/allocator/GBM.hpp>
#include <aquamarine/backend/Misc.hpp>

namespace Hyprtoolkit {
    typedef std::function<void(void)> FIdleCallback;

    class CWaylandWindow;
    class IWaylandWindow;
    class CWaylandLayer;
    class CWaylandOutput;
    class CWaylandSessionLockState;
    class CWaylandScreencopySession;
    class CWaylandIdleNotification;
    class CWaylandForeignToplevelWatcher;
    class CWaylandDataOffer;
    class CWaylandDragSource;
    class IDragSource;
    class IOutput;
    struct SDragSourceData;

    class CWaylandPlatform {
      public:
        CWaylandPlatform() = default;
        ~CWaylandPlatform();

        bool               attempt();

        void               initSeat();
        void               freeKeymap();
        void               initShell();
        bool               initDmabuf();
        void               initIM();
        void               initDataDevice();
        void               onDragLeave();
        SP<IDragSource>    startDrag(SP<CCWlSurface> origin, SDragSourceData&& data);
        void               setCursor(ePointerShape shape);

        bool               dispatchEvents();
        void               releaseProxies();

        void               setClipboard(std::vector<SClipboardOffer>&& offers);
        std::string        readClipboard();

        SP<IWaylandWindow> windowForSurf(wl_proxy* proxy);
        WP<CWaylandOutput> outputForHandle(uint32_t handle);

        void               onKey(uint32_t keycode, bool state);
        void               onKeyboardEnter(wl_proxy* surf, wl_array* keys);
        void               onKeyboardLeave();
        void               resetKeyboardState();
        void               startRepeatTimer();
        void               stopRepeatTimer();

        void               onRepeatTimerFire();

        void               onTouchDown(SP<IWaylandWindow> window, int32_t id, const Hyprutils::Math::Vector2D& local);
        void               onTouchMotion(int32_t id, const Hyprutils::Math::Vector2D& local);
        void               onTouchUp(int32_t id);
        void               onTouchCancel();

        void               dispatchAxisFrame();

        // serial of the last press of anything, or of the last enter if there wasn't one yet
        uint32_t                     inputSerial() const;

        SP<CWaylandSessionLockState> aquireSessionLock();

        // screencopy
        std::expected<SP<IScreencopySession>, eScreencopyError> createScreencopySession(const SP<IOutput>& output, const SScreencopyOptions& options);
        SP<Aquamarine::IBuffer>                                 allocateCaptureBuffer(const Hyprutils::Math::Vector2D& size, const Aquamarine::SDRMFormat& format);
        bool                                                    isOurDevice(dev_t device) const;

        std::expected<SP<IIdleNotification>, eIdleError>        createIdleNotification(const TimerDuration& timeout, const SIdleNotificationOptions& options);

        // foreign toplevels
        std::expected<SP<IForeignToplevelWatcher>, eForeignToplevelError> createForeignToplevelWatcher();

        // dmabuf formats
        std::vector<Aquamarine::SDRMFormat> m_dmabufFormats;

        SP<Aquamarine::CGBMAllocator>       m_allocator;

        // the allocator takes formats from a backend, and captures have different ones than windows
        SP<Aquamarine::CBackend> m_captureAqBackend;

        struct {
            wl_display* display = nullptr;

            // hw-s types
            Hyprutils::Memory::CSharedPointer<CCWlRegistry>                           registry;
            Hyprutils::Memory::CSharedPointer<CCWlSeat>                               seat;
            Hyprutils::Memory::CSharedPointer<CCWlShm>                                shm;
            Hyprutils::Memory::CSharedPointer<CCXdgWmBase>                            xdg;
            Hyprutils::Memory::CSharedPointer<CCWlCompositor>                         compositor;
            Hyprutils::Memory::CSharedPointer<CCZwpLinuxDmabufV1>                     dmabuf;
            Hyprutils::Memory::CSharedPointer<CCZwpLinuxDmabufFeedbackV1>             dmabufFeedback;
            Hyprutils::Memory::CSharedPointer<CCWpFractionalScaleManagerV1>           fractional;
            Hyprutils::Memory::CSharedPointer<CCWpViewporter>                         viewporter;
            Hyprutils::Memory::CSharedPointer<CCWlKeyboard>                           keyboard;
            Hyprutils::Memory::CSharedPointer<CCWlPointer>                            pointer;
            Hyprutils::Memory::CSharedPointer<CCWlTouch>                              touch;
            Hyprutils::Memory::CSharedPointer<CCWpCursorShapeManagerV1>               cursorShapeMgr;
            Hyprutils::Memory::CSharedPointer<CCWpCursorShapeDeviceV1>                cursorShapeDev;
            Hyprutils::Memory::CSharedPointer<CCZwpTextInputManagerV3>                textInputManager;
            Hyprutils::Memory::CSharedPointer<CCZwpTextInputV3>                       textInput;
            Hyprutils::Memory::CSharedPointer<CCZwlrLayerShellV1>                     layerShell;
            Hyprutils::Memory::CSharedPointer<CCWpLinuxDrmSyncobjManagerV1>           syncobj;
            Hyprutils::Memory::CSharedPointer<CCExtSessionLockManagerV1>              sessionLock;
            Hyprutils::Memory::CSharedPointer<CCZwpKeyboardShortcutsInhibitManagerV1> shortcutsInhibitMgr;
            Hyprutils::Memory::CSharedPointer<CCZxdgDecorationManagerV1>              xdgDecorationMgr;
            Hyprutils::Memory::CSharedPointer<CCExtOutputImageCaptureSourceManagerV1> captureSourceMgr;
            Hyprutils::Memory::CSharedPointer<CCExtImageCopyCaptureManagerV1>         copyCaptureMgr;
            Hyprutils::Memory::CSharedPointer<CCZxdgOutputManagerV1>                  xdgOutputMgr;
            Hyprutils::Memory::CSharedPointer<CCExtIdleNotifierV1>                    idleNotifier;
            Hyprutils::Memory::CSharedPointer<CCZwpIdleInhibitManagerV1>              idleInhibitMgr;
            Hyprutils::Memory::CSharedPointer<CCWlDataDeviceManager>                  dataDeviceManager;
            Hyprutils::Memory::CSharedPointer<CCWlDataDevice>                         dataDevice;
            std::vector<Hyprutils::Memory::CSharedPointer<CWaylandDataOffer>>         pendingOffers;
            Hyprutils::Memory::CSharedPointer<CWaylandDataOffer>                      currentOffer;
            Hyprutils::Memory::CSharedPointer<CCWlDataSource>                         currentSource;
            std::vector<SClipboardOffer>                                              currentSourceOffers;

            // bound per watcher, every bind gets told about every window
            std::optional<uint32_t> foreignToplevelMgrName;

            // control
            bool initialized  = false;
            bool dmabufFailed = false;

            struct {
                xkb_context*             xkbContext      = nullptr;
                xkb_keymap*              xkbKeymap       = nullptr;
                xkb_state*               xkbState        = nullptr;
                xkb_compose_state*       xkbComposeState = nullptr;
                uint32_t                 currentLayer    = 0;
                uint32_t                 repeatRate = 10, repeatDelay = 500;
                std::vector<uint32_t>    pressedKeys;
                Input::SKeyboardKeyEvent repeatKeyEvent;
                ASP<CTimer>              repeatTimer;
            } seatState;

            // scrolling is held until the frame, the source may come after the axis events
            struct {
                Hyprutils::Math::Vector2D delta;
                Hyprutils::Math::Vector2D value120;
                Input::eAxisSource        source = Input::AXIS_SOURCE_UNKNOWN;
                bool                      stopX = false, stopY = false;
                uint32_t                  timeMs = 0;
            } axisFrame;

            struct {
                bool                  entered = false, enabled = false;
                Hyprutils::Math::CBox cursorBox;
                std::string           preeditString;
                int                   preeditBegin = 0, preeditEnd = 0;
                std::string           commitString;
                size_t                deleteBefore = 0, deleteAfter = 0;

                std::string           originalString;
            } imState;
        } m_waylandState;

        struct {
            int         fd       = -1;
            std::string nodeName = "";
        } m_drmState;

        std::vector<SP<CWaylandOutput>> m_outputs;

        std::vector<WP<CWaylandWindow>> m_windows;
        std::vector<WP<CWaylandLayer>>  m_layers;
        WP<IWaylandWindow>              m_currentWindow;  // window the pointer is over
        WP<IWaylandWindow>              m_keyboardWindow; // window the compositor gave keyboard focus
        WP<IWaylandWindow>              m_touchWindow;    // window the tracked touch point went down on
        std::optional<int32_t>          m_touchId;
        uint32_t                        m_currentMods     = 0; // HT modifiers, not xkb
        uint32_t                        m_lastEnterSerial = 0;
        uint32_t                        m_lastInputSerial = 0; // key, button or touch press
        // xdg_toplevel.resize requires the serial of a button PRESS, not release.
        uint32_t                                   m_lastPointerButtonPressSerial = 0;

        WP<CWaylandSessionLockState>               m_sessionLockState;

        std::vector<WP<CWaylandScreencopySession>> m_screencopySessions;

        std::vector<WP<CWaylandIdleNotification>>  m_idleNotifications;

        // each with its own manager
        std::vector<WP<CWaylandForeignToplevelWatcher>> m_foreignToplevelWatchers;

        // the drag over one of our surfaces, if any
        struct {
            SP<CWaylandDataOffer> offer;
            WP<IWaylandWindow>    window;
        } m_drag;

        std::vector<WP<CWaylandDataOffer>> m_dataOffers;

        // the drag we started, until it ends
        SP<CWaylandDragSource> m_dragSource;

        // button or touch press, what drags start from
        uint32_t m_lastGrabSerial = 0;
    };

    inline UP<CWaylandPlatform> g_waylandPlatform;
}
