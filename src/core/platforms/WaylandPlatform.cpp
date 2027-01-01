#include "WaylandPlatform.hpp"

#include <algorithm>
#include <array>
#include <ranges>
#include <hyprutils/memory/Casts.hpp>
#include <hyprutils/os/FileDescriptor.hpp>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "../InternalBackend.hpp"
#include "../Input.hpp"
#include "../../element/Element.hpp"
#include "../../window/WaylandWindow.hpp"
#include "../../window/WaylandLayer.hpp"
#include "../../window/WaylandLockSurface.hpp"
#include "../../output/WaylandOutput.hpp"
#include "../../screencopy/WaylandScreencopySession.hpp"
#include "../../idle/WaylandIdleNotification.hpp"
#include "../../toplevel/WaylandForeignToplevel.hpp"
#include "../../sessionLock/WaylandSessionLock.hpp"
#include "../../helpers/Clipboard.hpp"
#include "../../dnd/WaylandDataOffer.hpp"
#include "../../dnd/WaylandDragSource.hpp"
#include "../../helpers/PipeIO.hpp"
#include "../../Macros.hpp"

#include <aquamarine/allocator/Swapchain.hpp>
#include <aquamarine/backend/Null.hpp>

#include <xf86drm.h>
#include <csignal>
#include <cstring>
#include <sys/mman.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

// the UI is blocked while waiting on whoever owns the selection
constexpr int      CLIPBOARD_TIMEOUT_MS = 1000;

static std::string fourccToName(uint32_t drmFormat) {
    auto        fmt  = drmGetFormatName(drmFormat);
    std::string name = fmt ? fmt : "unknown";
    free(fmt);
    return name;
}

// whoever we send the clipboard to can close the pipe early. This is a handler and not SIG_IGN,
// because that'd be inherited by everything the app launches.
static void surviveSigpipe() {
    struct sigaction current = {};
    if (sigaction(SIGPIPE, nullptr, &current) != 0 || current.sa_handler != SIG_DFL)
        return;

    struct sigaction action = {};
    action.sa_handler       = [](int) { ; };
    action.sa_flags         = SA_RESTART;
    sigaction(SIGPIPE, &action, nullptr);
}

bool CWaylandPlatform::attempt() {
    g_logger->log(HT_LOG_DEBUG, "Starting the Wayland platform");

    m_waylandState.seatState.xkbContext = xkb_context_new(XKB_CONTEXT_NO_FLAGS);

    m_waylandState.display = wl_display_connect(nullptr);

    if (!m_waylandState.display) {
        g_logger->log(HT_LOG_ERROR, "Wayland platform cannot start: wl_display_connect failed (is a wayland compositor running?)");
        return false;
    }

    auto XDGCURRENTDESKTOP = getenv("XDG_CURRENT_DESKTOP");
    g_logger->log(HT_LOG_DEBUG, "Connected to a wayland compositor: {}", (XDGCURRENTDESKTOP ? XDGCURRENTDESKTOP : "unknown (XDG_CURRENT_DEKSTOP unset?)"));

    m_waylandState.registry = makeShared<CCWlRegistry>((wl_proxy*)wl_display_get_registry(m_waylandState.display));

    g_logger->log(HT_LOG_DEBUG, "Got registry at 0x{:x}", (uintptr_t)m_waylandState.registry->resource());

    m_waylandState.registry->setGlobal([this](CCWlRegistry* r, uint32_t id, const char* name, uint32_t version) {
        TRACE(g_logger->log(HT_LOG_TRACE, " | received global: {} (version {}) with id {}", name, version, id));

        const std::string NAME = name;

        // never above what the compositor offers, that's a protocol error
        const auto BIND = [&](const wl_interface* interface, uint32_t wanted) {
            const auto BOUND = std::min(version, wanted);
            TRACE(g_logger->log(HT_LOG_TRACE, "  > binding to global: {} (version {}) with id {}", name, BOUND, id));
            return (wl_proxy*)wl_registry_bind((wl_registry*)m_waylandState.registry->resource(), id, interface, BOUND);
        };

        // too old globals stay unbound, the protocol check after the roundtrip reports them
        const auto NEW_ENOUGH = [&](uint32_t minimum) {
            if (version >= minimum)
                return true;

            g_logger->log(HT_LOG_ERROR, "{} version {} is too old, {} is required", name, version, minimum);
            return false;
        };

        if (NAME == "wl_seat" && !m_waylandState.seat) {
            // Bind only the first seat. Rebinding on every wl_seat global would leave us on
            // whichever seat the compositor advertised last, which may not carry the user's input.
            m_waylandState.seat = makeShared<CCWlSeat>(BIND(&wl_seat_interface, 9));
            initSeat();
        } else if (NAME == "xdg_wm_base") {
            m_waylandState.xdg = makeShared<CCXdgWmBase>(BIND(&xdg_wm_base_interface, 6));
            initShell();
        } else if (NAME == "wl_compositor") {
            // damage_buffer is v4
            if (NEW_ENOUGH(4))
                m_waylandState.compositor = makeShared<CCWlCompositor>(BIND(&wl_compositor_interface, 6));
        } else if (NAME == "wl_shm") {
            m_waylandState.shm = makeShared<CCWlShm>(BIND(&wl_shm_interface, 1));
        } else if (NAME == "wp_viewporter") {
            m_waylandState.viewporter = makeShared<CCWpViewporter>(BIND(&wp_viewporter_interface, 1));
        } else if (NAME == wp_fractional_scale_manager_v1_interface.name) {
            m_waylandState.fractional = makeShared<CCWpFractionalScaleManagerV1>(BIND(&wp_fractional_scale_manager_v1_interface, 1));
        } else if (NAME == wp_cursor_shape_manager_v1_interface.name) {
            m_waylandState.cursorShapeMgr = makeShared<CCWpCursorShapeManagerV1>(BIND(&wp_cursor_shape_manager_v1_interface, 1));
        } else if (NAME == zwp_text_input_manager_v3_interface.name) {
            m_waylandState.textInputManager = makeShared<CCZwpTextInputManagerV3>(BIND(&zwp_text_input_manager_v3_interface, 1));
        } else if (NAME == zwlr_layer_shell_v1_interface.name) {
            m_waylandState.layerShell = makeShared<CCZwlrLayerShellV1>(BIND(&zwlr_layer_shell_v1_interface, 5));
        } else if (NAME == wp_linux_drm_syncobj_manager_v1_interface.name) {
            m_waylandState.syncobj = makeShared<CCWpLinuxDrmSyncobjManagerV1>(BIND(&wp_linux_drm_syncobj_manager_v1_interface, 1));
        } else if (NAME == "zwp_linux_dmabuf_v1") {
            // get_default_feedback is v4
            if (!NEW_ENOUGH(4))
                return;

            m_waylandState.dmabuf = makeShared<CCZwpLinuxDmabufV1>(BIND(&zwp_linux_dmabuf_v1_interface, 4));
            if (!initDmabuf()) {
                g_logger->log(HT_LOG_ERROR, "Wayland platform cannot start: zwp_linux_dmabuf_v1 init failed");
                m_waylandState.dmabufFailed = true;
            }
        } else if (NAME == wl_output_interface.name) {
            auto newOutput = makeShared<CWaylandOutput>(BIND(&wl_output_interface, 4), id);
            m_outputs.emplace_back(newOutput);
            if (m_waylandState.xdgOutputMgr)
                newOutput->initXdgOutput(m_waylandState.xdgOutputMgr);

            wl_display_roundtrip(m_waylandState.display); // sync display. We emit a new event where the user expects full data. this is not a common event, sync is ok.
            if (m_waylandState.initialized)
                g_backend->m_events.outputAdded.emit(newOutput);
        } else if (NAME == zxdg_output_manager_v1_interface.name) {
            m_waylandState.xdgOutputMgr = makeShared<CCZxdgOutputManagerV1>(BIND(&zxdg_output_manager_v1_interface, 3));
            for (const auto& o : m_outputs) {
                o->initXdgOutput(m_waylandState.xdgOutputMgr);
            }

            wl_display_roundtrip(m_waylandState.display); // same as for outputs
        } else if (NAME == ext_session_lock_manager_v1_interface.name) {
            m_waylandState.sessionLock = makeShared<CCExtSessionLockManagerV1>(BIND(&ext_session_lock_manager_v1_interface, 1));
        } else if (NAME == wl_data_device_manager_interface.name) {
            m_waylandState.dataDeviceManager = makeShared<CCWlDataDeviceManager>(BIND(&wl_data_device_manager_interface, 3));
        } else if (NAME == zwp_keyboard_shortcuts_inhibit_manager_v1_interface.name) {
            m_waylandState.shortcutsInhibitMgr = makeShared<CCZwpKeyboardShortcutsInhibitManagerV1>(BIND(&zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1));
        } else if (NAME == zxdg_decoration_manager_v1_interface.name) {
            m_waylandState.xdgDecorationMgr = makeShared<CCZxdgDecorationManagerV1>(BIND(&zxdg_decoration_manager_v1_interface, 1));
        } else if (NAME == ext_output_image_capture_source_manager_v1_interface.name) {
            m_waylandState.captureSourceMgr = makeShared<CCExtOutputImageCaptureSourceManagerV1>(BIND(&ext_output_image_capture_source_manager_v1_interface, 1));
        } else if (NAME == ext_image_copy_capture_manager_v1_interface.name) {
            m_waylandState.copyCaptureMgr = makeShared<CCExtImageCopyCaptureManagerV1>(BIND(&ext_image_copy_capture_manager_v1_interface, 1));
        } else if (NAME == ext_idle_notifier_v1_interface.name) {
            // get_input_idle_notification is v2
            m_waylandState.idleNotifier = makeShared<CCExtIdleNotifierV1>(BIND(&ext_idle_notifier_v1_interface, 2));
        } else if (NAME == zwp_idle_inhibit_manager_v1_interface.name) {
            m_waylandState.idleInhibitMgr = makeShared<CCZwpIdleInhibitManagerV1>(BIND(&zwp_idle_inhibit_manager_v1_interface, 1));
        } else if (NAME == zwlr_foreign_toplevel_manager_v1_interface.name) {
            m_waylandState.foreignToplevelMgrName = id;
        }
    });
    m_waylandState.registry->setGlobalRemove([this](CCWlRegistry* r, uint32_t id) {
        TRACE(g_logger->log(HT_LOG_TRACE, "Global {} removed", id));

        if (m_waylandState.foreignToplevelMgrName == id)
            m_waylandState.foreignToplevelMgrName.reset();

        if (m_sessionLockState)
            m_sessionLockState->onOutputRemoved(id);

        auto outputIt = std::ranges::find_if(m_outputs, [id](const auto& other) { return other->m_id == id; });
        if (outputIt != m_outputs.end()) {
            (*outputIt)->m_events.removed.emit();
            m_outputs.erase(outputIt);
        }
    });

    wl_display_roundtrip(m_waylandState.display);

    if (!m_waylandState.xdg || !m_waylandState.compositor || !m_waylandState.seat || !m_waylandState.dmabuf || m_waylandState.dmabufFailed || !m_waylandState.shm) {
        g_logger->log(HT_LOG_ERROR, "Wayland platform cannot start: Missing protocols");
        return false;
    }

    if (m_waylandState.textInputManager)
        initIM();

    if (m_waylandState.dataDeviceManager)
        initDataDevice();

    dispatchEvents();

    m_waylandState.initialized = true;
    for (const auto& o : m_outputs) {
        g_backend->m_events.outputAdded.emit(o);
    }

    return true;
}

CWaylandPlatform::~CWaylandPlatform() {
    m_outputs.clear();

    // the allocator closes it, if there is one
    if (m_drmState.fd >= 0 && !m_allocator)
        close(m_drmState.fd);

    freeKeymap();

    if (m_waylandState.seatState.xkbContext)
        xkb_context_unref(m_waylandState.seatState.xkbContext);

    const auto DPY = m_waylandState.display;
    m_drag         = {};
    m_dragSource   = nullptr;
    m_waylandState = {};
    if (DPY)
        wl_display_disconnect(DPY);
}

void CWaylandPlatform::releaseProxies() {
    // by value: a release can drop the last ref and the destructor erases from the list
    const auto release = [](auto windows) {
        for (const auto& w : windows) {
            if (const auto window = w.lock())
                window->releaseWayland();
        }
    };

    release(m_windows);
    release(m_layers);

    if (const auto lock = m_sessionLockState.lock()) {
        release(lock->m_lockSurfaces);
        lock->m_lock.reset();
    }

    for (const auto& s : m_screencopySessions) {
        if (const auto session = s.lock())
            session->releaseWayland();
    }

    for (const auto& n : m_idleNotifications) {
        if (const auto notification = n.lock())
            notification->releaseWayland();
    }

    for (const auto& w : m_foreignToplevelWatchers) {
        if (const auto watcher = w.lock())
            watcher->releaseWayland();
    }

    // apps can keep drag offers and sources around
    for (const auto& o : m_dataOffers) {
        if (const auto offer = o.lock())
            offer->releaseWayland();
    }

    if (m_dragSource)
        m_dragSource->releaseWayland();

    for (const auto& o : m_outputs) {
        o->m_xdgOutput.reset();
        o->m_wlOutput.reset();
    }
}

bool CWaylandPlatform::dispatchEvents() {
    int ret = 0;
    do {
        ret = wl_display_dispatch_pending(m_waylandState.display);
    } while (ret > 0);

    if (ret < 0)
        return false;

    return wl_display_flush(m_waylandState.display) >= 0 || errno == EAGAIN;
}

SP<IWaylandWindow> CWaylandPlatform::windowForSurf(wl_proxy* proxy) {
    for (const auto& w : m_windows) {
        if (!w)
            continue;

        if (const auto found = w->windowForSurf(proxy))
            return found;
    }

    for (const auto& w : m_layers) {
        if (!w)
            continue;

        if (const auto found = w->windowForSurf(proxy))
            return found;
    }

    if (m_sessionLockState) {
        for (const auto& w : m_sessionLockState->m_lockSurfaces) {
            if (!w)
                continue;

            if (w->m_waylandState.surface && w->m_waylandState.surface->resource() == proxy)
                return w.lock();
        }
    }
    return nullptr;
}

WP<CWaylandOutput> CWaylandPlatform::outputForHandle(uint32_t handle) {
    for (const auto& o : m_outputs) {
        if (o->m_id == handle)
            return o;
    }
    return SP<CWaylandOutput>{};
}

void CWaylandPlatform::initIM() {
    m_waylandState.textInput = makeShared<CCZwpTextInputV3>(m_waylandState.textInputManager->sendGetTextInput(m_waylandState.seat->resource()));

    m_waylandState.textInput->setEnter([this](CCZwpTextInputV3* r, wl_proxy* surf) {
        m_waylandState.imState.entered = true;
        m_waylandState.imState.enabled = false;

        // refreshing the preedit makes the element activate the IM for itself
        const auto WINDOW = windowForSurf(surf);
        if (const auto ELEMENT = WINDOW ? WINDOW->m_keyboardFocus.lock() : nullptr)
            ELEMENT->imCommitNewText("");
    });

    m_waylandState.textInput->setLeave([this](CCZwpTextInputV3* r, wl_proxy* surf) {
        if (m_waylandState.imState.enabled) {
            r->sendDisable();
            r->sendCommit();
        }

        m_waylandState.imState = {};

        // we won't get a done for the preedit anymore
        const auto WINDOW = windowForSurf(surf);
        if (const auto ELEMENT = WINDOW ? WINDOW->m_keyboardFocus.lock() : nullptr)
            ELEMENT->imCommitNewText("");
    });

    m_waylandState.textInput->setPreeditString([this](CCZwpTextInputV3* r, const char* s, int32_t begin, int32_t end) {
        m_waylandState.imState.preeditBegin  = begin;
        m_waylandState.imState.preeditEnd    = end;
        m_waylandState.imState.preeditString = s ? s : "";
    });

    m_waylandState.textInput->setDeleteSurroundingText([this](CCZwpTextInputV3* r, uint32_t bef, uint32_t aft) {
        m_waylandState.imState.deleteAfter  = aft;
        m_waylandState.imState.deleteBefore = bef;
    });

    m_waylandState.textInput->setCommitString([this](CCZwpTextInputV3* r, const char* s) { m_waylandState.imState.commitString = s ? s : ""; });

    m_waylandState.textInput->setDone([this](CCZwpTextInputV3* r, uint32_t serial) {
        auto& im = m_waylandState.imState;

        // this is only valid for one done, anything still relevant is sent again
        const auto COMMIT  = std::exchange(im.commitString, "");
        const auto PREEDIT = std::exchange(im.preeditString, "");
        im.preeditBegin    = 0;
        im.preeditEnd      = 0;
        im.deleteBefore    = 0;
        im.deleteAfter     = 0;

        // hold a ref: handlers can drop the last one
        const auto ELEMENT = m_keyboardWindow ? m_keyboardWindow->m_keyboardFocus.lock() : nullptr;
        if (!ELEMENT)
            return;

        // FIXME: this is incomplete. Very incomplete, but works for CJK IMEs just fine.

        if (!COMMIT.empty()) {
            ELEMENT->imCommitNewText(COMMIT);
            ELEMENT->imApplyText();
        }

        // applying text already clears the previous preedit
        if (COMMIT.empty() || !PREEDIT.empty())
            ELEMENT->imCommitNewText(PREEDIT);
    });
}

void CWaylandPlatform::initSeat() {
    m_waylandState.seat->setCapabilities([this](CCWlSeat* r, wl_seat_capability cap) {
        const bool HAS_KEYBOARD = ((uint32_t)cap) & WL_SEAT_CAPABILITY_KEYBOARD;
        const bool HAS_POINTER  = ((uint32_t)cap) & WL_SEAT_CAPABILITY_POINTER;
        const bool HAS_TOUCH    = ((uint32_t)cap) & WL_SEAT_CAPABILITY_TOUCH;

        if (HAS_KEYBOARD && !m_waylandState.keyboard) {
            m_waylandState.keyboard = makeShared<CCWlKeyboard>(m_waylandState.seat->sendGetKeyboard());

            m_waylandState.keyboard->setKeymap([this](CCWlKeyboard*, wl_keyboard_keymap_format format, int32_t fd, uint32_t size) {
                const Hyprutils::OS::CFileDescriptor FD{fd};

                if (!m_waylandState.seatState.xkbContext)
                    return;

                if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
                    g_logger->log(HT_LOG_ERROR, "wayland: couldn't recognize keymap");
                    return;
                }

                const char* buf = (const char*)mmap(nullptr, size, PROT_READ, MAP_PRIVATE, FD.get(), 0);
                if (buf == MAP_FAILED) {
                    g_logger->log(HT_LOG_ERROR, "wayland: failed to mmap xkb keymap: {}", errno);
                    return;
                }

                freeKeymap();

                m_waylandState.seatState.xkbKeymap =
                    xkb_keymap_new_from_buffer(m_waylandState.seatState.xkbContext, buf, size - 1, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);

                munmap((void*)buf, size);

                if (!m_waylandState.seatState.xkbKeymap) {
                    g_logger->log(HT_LOG_ERROR, "wayland: failed to compile xkb keymap");
                    return;
                }

                m_waylandState.seatState.xkbState = xkb_state_new(m_waylandState.seatState.xkbKeymap);
                if (!m_waylandState.seatState.xkbState) {
                    g_logger->log(HT_LOG_ERROR, "wayland: failed to create xkb state");
                    return;
                }

                const auto PCOMOPOSETABLE = xkb_compose_table_new_from_locale(m_waylandState.seatState.xkbContext, setlocale(LC_CTYPE, nullptr), XKB_COMPOSE_COMPILE_NO_FLAGS);

                if (!PCOMOPOSETABLE) {
                    g_logger->log(HT_LOG_ERROR, "wayland: failed to create xkb compose table");
                    return;
                }

                m_waylandState.seatState.xkbComposeState = xkb_compose_state_new(PCOMOPOSETABLE, XKB_COMPOSE_STATE_NO_FLAGS);

                // the state holds its own ref
                xkb_compose_table_unref(PCOMOPOSETABLE);
            });

            m_waylandState.keyboard->setModifiers([this](CCWlKeyboard* r, uint32_t serial, uint32_t mods_depressed, uint32_t mods_latched, uint32_t mods_locked, uint32_t group) {
                if (!m_waylandState.seatState.xkbKeymap || !m_waylandState.seatState.xkbState)
                    return;

                if (group != m_waylandState.seatState.currentLayer)
                    m_waylandState.seatState.currentLayer = group;

                xkb_state_update_mask(m_waylandState.seatState.xkbState, mods_depressed, mods_latched, mods_locked, 0, 0, group);

                m_currentMods       = 0;
                const auto XKB_MASK = mods_depressed | mods_latched | mods_locked;

#define GET_MOD_STATE(xkb, ht)                                                                                                                                                     \
    {                                                                                                                                                                              \
        auto idx = xkb_map_mod_get_index(m_waylandState.seatState.xkbKeymap, xkb);                                                                                                 \
        m_currentMods |= (XKB_MASK & (1 << idx)) ? ht : 0;                                                                                                                         \
    }

                GET_MOD_STATE(XKB_MOD_NAME_SHIFT, Input::HT_MODIFIER_SHIFT);
                GET_MOD_STATE(XKB_MOD_NAME_CAPS, Input::HT_MODIFIER_CAPS);
                GET_MOD_STATE(XKB_MOD_NAME_CTRL, Input::HT_MODIFIER_CTRL);
                GET_MOD_STATE(XKB_MOD_NAME_ALT, Input::HT_MODIFIER_ALT);
                GET_MOD_STATE(XKB_MOD_NAME_NUM, Input::HT_MODIFIER_MOD2);
                GET_MOD_STATE("Mod3", Input::HT_MODIFIER_MOD3);
                GET_MOD_STATE(XKB_MOD_NAME_LOGO, Input::HT_MODIFIER_META);
                GET_MOD_STATE("Mod5", Input::HT_MODIFIER_MOD5);

#undef GET_MOD_STATE
            });

            m_waylandState.keyboard->setKey([this](CCWlKeyboard* r, uint32_t serial, uint32_t time, uint32_t key, wl_keyboard_key_state state) {
                if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
                    m_lastInputSerial = serial;

                onKey(key, state == WL_KEYBOARD_KEY_STATE_PRESSED);
            });

            m_waylandState.keyboard->setRepeatInfo([this](CCWlKeyboard* r, uint32_t rate, uint32_t delay) { //
                m_waylandState.seatState.repeatRate  = rate;
                m_waylandState.seatState.repeatDelay = delay;
            });

            // keyboard focus follows what the compositor focuses, not where the pointer is. without
            // this a freshly opened dialog (e.g. a polkit prompt) gets no keys until the pointer
            // enters it, so a programmatically focused field could not be typed into.
            m_waylandState.keyboard->setEnter([this](CCWlKeyboard* r, uint32_t serial, wl_proxy* surf, wl_array* keys) { onKeyboardEnter(surf, keys); });

            m_waylandState.keyboard->setLeave([this](CCWlKeyboard* r, uint32_t serial, wl_proxy* surf) { onKeyboardLeave(); });

        } else if (!HAS_KEYBOARD && m_waylandState.keyboard) {
            onKeyboardLeave();
            m_waylandState.keyboard.reset();
        }

        if (HAS_POINTER && !m_waylandState.pointer) {
            m_waylandState.pointer = makeShared<CCWlPointer>(m_waylandState.seat->sendGetPointer());

            m_waylandState.pointer->setEnter([this](CCWlPointer* r, uint32_t serial, wl_proxy* surf, wl_fixed_t x, wl_fixed_t y) {
                auto w = windowForSurf(surf);

                if (!w)
                    return;

                Vector2D local = {wl_fixed_to_double(x), wl_fixed_to_double(y)};

                // setting the cursor needs the serial of this enter
                m_lastEnterSerial = serial;
                setCursor(HT_POINTER_ARROW);

                w->mouseEnter(local);
                m_currentWindow = w;
            });

            m_waylandState.pointer->setLeave([this](CCWlPointer* r, uint32_t serial, wl_proxy* surf) {
                auto w = windowForSurf(surf);

                if (!w)
                    return;

                w->mouseLeave();
                m_currentWindow.reset();
            });

            m_waylandState.pointer->setMotion([this](CCWlPointer* r, uint32_t time, wl_fixed_t x, wl_fixed_t y) {
                // hold a ref: handlers can drop the last one, e.g. closing a popup
                const auto window = m_currentWindow.lock();
                if (!window)
                    return;

                Vector2D local = {wl_fixed_to_double(x), wl_fixed_to_double(y)};

                window->mouseMove(local);
            });

            m_waylandState.pointer->setButton([this](CCWlPointer* r, uint32_t serial, uint32_t time, uint32_t button, wl_pointer_button_state state) {
                const auto window = m_currentWindow.lock();
                if (!window)
                    return;

                if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
                    m_lastPointerButtonPressSerial = serial;
                    m_lastInputSerial              = serial;
                    m_lastGrabSerial               = serial;
                }

                window->mouseButton(Input::buttonFromWayland(button), state == WL_POINTER_BUTTON_STATE_PRESSED);
            });

            m_waylandState.pointer->setAxisSource(
                [this](CCWlPointer* r, wl_pointer_axis_source source) { m_waylandState.axisFrame.source = Input::axisSourceFromWayland(source); });

            m_waylandState.pointer->setAxisValue120([this](CCWlPointer* r, wl_pointer_axis axis, int32_t value120) {
                auto& frame = m_waylandState.axisFrame;
                if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
                    frame.value120.x += value120;
                else
                    frame.value120.y += value120;
            });

            // seat v5-v7 send whole notches instead, v8+ only send value120
            m_waylandState.pointer->setAxisDiscrete([this](CCWlPointer* r, wl_pointer_axis axis, int32_t discrete) {
                auto& frame = m_waylandState.axisFrame;
                if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
                    frame.value120.x += discrete * 120;
                else
                    frame.value120.y += discrete * 120;
            });

            m_waylandState.pointer->setAxis([this](CCWlPointer* r, uint32_t time, wl_pointer_axis axis, wl_fixed_t delta) {
                auto& frame  = m_waylandState.axisFrame;
                frame.timeMs = time;
                if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
                    frame.delta.x += wl_fixed_to_double(delta);
                else
                    frame.delta.y += wl_fixed_to_double(delta);

                // there are no frames to wait for
                if (wl_proxy_get_version(r->resource()) < WL_POINTER_FRAME_SINCE_VERSION)
                    dispatchAxisFrame();
            });

            m_waylandState.pointer->setAxisStop([this](CCWlPointer* r, uint32_t time, wl_pointer_axis axis) {
                auto& frame  = m_waylandState.axisFrame;
                frame.timeMs = time;
                if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
                    frame.stopX = true;
                else
                    frame.stopY = true;
            });

            m_waylandState.pointer->setFrame([this](CCWlPointer* r) { dispatchAxisFrame(); });

            if (m_waylandState.cursorShapeMgr)
                m_waylandState.cursorShapeDev = makeShared<CCWpCursorShapeDeviceV1>(m_waylandState.cursorShapeMgr->sendGetPointer(m_waylandState.pointer->resource()));

        } else if (!HAS_POINTER && m_waylandState.pointer) {
            m_waylandState.pointer.reset();
            m_waylandState.cursorShapeDev.reset();
        }

        if (HAS_TOUCH && !m_waylandState.touch) {
            m_waylandState.touch = makeShared<CCWlTouch>(m_waylandState.seat->sendGetTouch());

            m_waylandState.touch->setDown([this](CCWlTouch* r, uint32_t serial, uint32_t time, wl_proxy* surf, int32_t id, wl_fixed_t x, wl_fixed_t y) {
                m_lastInputSerial = serial;
                m_lastGrabSerial  = serial;
                onTouchDown(windowForSurf(surf), id, {wl_fixed_to_double(x), wl_fixed_to_double(y)});
            });
            m_waylandState.touch->setMotion(
                [this](CCWlTouch* r, uint32_t time, int32_t id, wl_fixed_t x, wl_fixed_t y) { onTouchMotion(id, {wl_fixed_to_double(x), wl_fixed_to_double(y)}); });
            m_waylandState.touch->setUp([this](CCWlTouch* r, uint32_t serial, uint32_t time, int32_t id) { onTouchUp(id); });
            m_waylandState.touch->setCancel([this](CCWlTouch* r) { onTouchCancel(); });
        } else if (!HAS_TOUCH && m_waylandState.touch) {
            onTouchCancel();
            m_waylandState.touch.reset();
        }
    });
}

void CWaylandPlatform::freeKeymap() {
    auto& seat = m_waylandState.seatState;

    // these all accept null
    xkb_compose_state_unref(seat.xkbComposeState);
    xkb_state_unref(seat.xkbState);
    xkb_keymap_unref(seat.xkbKeymap);

    seat.xkbComposeState = nullptr;
    seat.xkbState        = nullptr;
    seat.xkbKeymap       = nullptr;
}

void CWaylandPlatform::initShell() {
    m_waylandState.xdg->setPing([](CCXdgWmBase* r, uint32_t serial) { r->sendPong(serial); });
}

void CWaylandPlatform::initDataDevice() {
    if (!m_waylandState.dataDeviceManager || !m_waylandState.seat)
        return;

    surviveSigpipe();

    m_waylandState.dataDevice = makeShared<CCWlDataDevice>(m_waylandState.dataDeviceManager->sendGetDataDevice(m_waylandState.seat.get()));

    m_waylandState.dataDevice->setDataOffer([this](CCWlDataDevice*, wl_proxy* offer) {
        const auto OFFER = CWaylandDataOffer::create(offer);
        m_waylandState.pendingOffers.emplace_back(OFFER);

        std::erase_if(m_dataOffers, [](const auto& o) { return !o; });
        m_dataOffers.emplace_back(OFFER);
    });

    m_waylandState.dataDevice->setEnter([this](CCWlDataDevice*, uint32_t serial, wl_proxy* surf, wl_fixed_t x, wl_fixed_t y, wl_proxy* offer) {
        // we never got a leave for the last one
        onDragLeave();

        auto&      pending = m_waylandState.pendingOffers;
        const auto IT      = std::ranges::find_if(pending, [offer](const auto& po) { return po && po->m_offer->resource() == offer; });

        // a drag without data, which a client can only start within itself
        if (IT == pending.end())
            return;

        const auto OFFER = *IT;
        pending.erase(IT);

        const auto WINDOW = windowForSurf(surf);
        if (!WINDOW)
            return;

        OFFER->m_enterSerial = serial;
        m_drag               = {.offer = OFFER, .window = WINDOW};

        WINDOW->dragEnter(OFFER, {wl_fixed_to_double(x), wl_fixed_to_double(y)});
    });

    m_waylandState.dataDevice->setMotion([this](CCWlDataDevice*, uint32_t time, wl_fixed_t x, wl_fixed_t y) {
        if (const auto WINDOW = m_drag.window.lock())
            WINDOW->dragMotion({wl_fixed_to_double(x), wl_fixed_to_double(y)});
    });

    m_waylandState.dataDevice->setLeave([this](CCWlDataDevice*) { onDragLeave(); });

    m_waylandState.dataDevice->setDrop([this](CCWlDataDevice*) {
        const auto DRAG = std::exchange(m_drag, {});
        if (!DRAG.offer)
            return;

        DRAG.offer->m_dropped = true;

        if (const auto WINDOW = DRAG.window.lock())
            WINDOW->drop();
    });

    m_waylandState.dataDevice->setSelection([this](CCWlDataDevice*, wl_proxy* offer) {
        auto& pending = m_waylandState.pendingOffers;
        if (!offer) {
            m_waylandState.currentOffer.reset();
            pending.clear();
            return;
        }
        const auto IT               = std::ranges::find_if(pending, [offer](const auto& po) { return po && po->m_offer->resource() == offer; });
        m_waylandState.currentOffer = IT != pending.end() ? *IT : nullptr;
        pending.clear();
    });
}

void CWaylandPlatform::onDragLeave() {
    const auto DRAG = std::exchange(m_drag, {});

    if (const auto WINDOW = DRAG.window.lock())
        WINDOW->dragLeave();
}

SP<IDragSource> CWaylandPlatform::startDrag(SP<CCWlSurface> origin, SDragSourceData&& data) {
    if (!m_waylandState.dataDeviceManager || !m_waylandState.dataDevice || !m_lastGrabSerial)
        return nullptr;

    if (data.mimeTypes.empty() || !data.provider || !(data.actions & (HT_DND_ACTION_COPY | HT_DND_ACTION_MOVE | HT_DND_ACTION_ASK))) {
        g_logger->log(HT_LOG_ERROR, "dnd: a drag needs a mime type, a provider and an action");
        return nullptr;
    }

    // there's only one drag at a time
    if (m_dragSource)
        m_dragSource->cancel();

    m_dragSource = CWaylandDragSource::create(makeShared<CCWlDataSource>(m_waylandState.dataDeviceManager->sendCreateDataSource()), std::move(data));

    m_waylandState.dataDevice->sendStartDrag(m_dragSource->m_source.get(), origin.get(), nullptr, m_lastGrabSerial);
    wl_display_flush(m_waylandState.display);

    return m_dragSource;
}

void CWaylandPlatform::setClipboard(std::vector<SClipboardOffer>&& offers) {
    if (!m_waylandState.dataDeviceManager || !m_waylandState.dataDevice)
        return;

    m_waylandState.currentSourceOffers = std::move(offers);

    m_waylandState.currentSource = makeShared<CCWlDataSource>(m_waylandState.dataDeviceManager->sendCreateDataSource());

    for (const auto& offer : m_waylandState.currentSourceOffers) {
        m_waylandState.currentSource->sendOffer(offer.mimeType.c_str());
    }

    m_waylandState.currentSource->setSend([this](CCWlDataSource*, const char* mime, int32_t fd) {
        const Hyprutils::OS::CFileDescriptor FD{fd};

        const auto                           OFFER = std::ranges::find(m_waylandState.currentSourceOffers, std::string_view{mime}, &SClipboardOffer::mimeType);
        if (OFFER == m_waylandState.currentSourceOffers.end())
            return;

        writeAll(FD.get(), {rc<const char*>(OFFER->data.data()), OFFER->data.size()});
    });

    m_waylandState.currentSource->setCancelled([this](CCWlDataSource*) {
        m_waylandState.currentSourceOffers.clear();

        // destroys this closure, has to be last
        m_waylandState.currentSource.reset();
    });

    m_waylandState.dataDevice->sendSetSelection(m_waylandState.currentSource.get(), inputSerial());
    wl_display_flush(m_waylandState.display);
}

std::string CWaylandPlatform::readClipboard() {
    // we'd be reading a pipe only we can write to
    if (m_waylandState.currentSource)
        return Clipboard::textOf(m_waylandState.currentSourceOffers).value_or("");

    auto& offer = m_waylandState.currentOffer;
    if (!offer)
        return {};

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0)
        return {};

    offer->m_offer->sendReceive("text/plain;charset=utf-8", fds[1]);
    close(fds[1]);
    wl_display_roundtrip(m_waylandState.display);

    std::string            out;
    std::array<char, 4096> buf{};
    for (;;) {
        pollfd    pfd    = {.fd = fds[0], .events = POLLIN};
        const int POLLED = poll(&pfd, 1, CLIPBOARD_TIMEOUT_MS);
        if (POLLED < 0 && errno == EINTR)
            continue;

        // don't paste half of it
        if (POLLED <= 0) {
            g_logger->log(HT_LOG_ERROR, "wayland: clipboard source didn't respond in time");
            out.clear();
            break;
        }

        const ssize_t N = read(fds[0], buf.data(), buf.size());
        if (N > 0)
            out.append(buf.data(), (size_t)N);
        else if (N == 0 || errno != EINTR)
            break;
    }
    close(fds[0]);
    return out;
}

bool CWaylandPlatform::initDmabuf() {
    m_waylandState.dmabufFeedback = makeShared<CCZwpLinuxDmabufFeedbackV1>(m_waylandState.dmabuf->sendGetDefaultFeedback());
    if (!m_waylandState.dmabufFeedback) {
        g_logger->log(HT_LOG_ERROR, "initDmabuf: failed to get default feedback");
        return false;
    }

    m_waylandState.dmabufFeedback->setDone([this](CCZwpLinuxDmabufFeedbackV1* r) {
        // no-op
        g_logger->log(HT_LOG_DEBUG, "zwp_linux_dmabuf_v1: Got done");
    });

    m_waylandState.dmabufFeedback->setMainDevice([this](CCZwpLinuxDmabufFeedbackV1* r, wl_array* deviceArr) {
        g_logger->log(HT_LOG_DEBUG, "zwp_linux_dmabuf_v1: Got main device");

        dev_t device;
        ASSERT(deviceArr->size == sizeof(device));
        memcpy(&device, deviceArr->data, sizeof(device));

        drmDevice* drmDev;
        if (drmGetDeviceFromDevId(device, /* flags */ 0, &drmDev) != 0) {
            g_logger->log(HT_LOG_ERROR, "zwp_linux_dmabuf_v1: drmGetDeviceFromDevId failed");
            return;
        }

        const char* name = nullptr;
        if (drmDev->available_nodes & (1 << DRM_NODE_RENDER))
            name = drmDev->nodes[DRM_NODE_RENDER];
        else {
            // Likely a split display/render setup. Pick the primary node and hope
            // Mesa will open the right render node under-the-hood.
            ASSERT(drmDev->available_nodes & (1 << DRM_NODE_PRIMARY));
            name = drmDev->nodes[DRM_NODE_PRIMARY];
            g_logger->log(HT_LOG_WARNING, "zwp_linux_dmabuf_v1: DRM device has no render node, using primary.");
        }

        if (!name) {
            g_logger->log(HT_LOG_ERROR, "zwp_linux_dmabuf_v1: no node name");
            return;
        }

        m_drmState.nodeName = name;

        drmFreeDevice(&drmDev);

        g_logger->log(HT_LOG_DEBUG, "zwp_linux_dmabuf_v1: Got node {}", m_drmState.nodeName);
    });

    m_waylandState.dmabufFeedback->setFormatTable([this](CCZwpLinuxDmabufFeedbackV1* r, int32_t fd, uint32_t size) {
#pragma pack(push, 1)
        struct wlDrmFormatMarshalled {
            uint32_t drmFormat;
            char     pad[4];
            uint64_t modifier;
        };
#pragma pack(pop)
        static_assert(sizeof(wlDrmFormatMarshalled) == 16);

        const Hyprutils::OS::CFileDescriptor FD{fd};

        auto                                 formatTable = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, FD.get(), 0);
        if (formatTable == MAP_FAILED) {
            g_logger->log(HT_LOG_ERROR, "zwp_linux_dmabuf_v1: Failed to mmap the format table");
            return;
        }

        const auto FORMATS = (wlDrmFormatMarshalled*)formatTable;

        for (size_t i = 0; i < size / 16; ++i) {
            auto& fmt = FORMATS[i];

            auto  modName = drmGetFormatModifierName(fmt.modifier);
            g_logger->log(HT_LOG_DEBUG, "zwp_linux_dmabuf_v1: Got format {} with modifier {}", fourccToName(fmt.drmFormat), modName ? modName : "UNKNOWN");
            free(modName);

            auto it = std::ranges::find_if(m_dmabufFormats, [&fmt](const auto& e) { return e.drmFormat == fmt.drmFormat; });
            if (it == m_dmabufFormats.end()) {
                m_dmabufFormats.emplace_back(Aquamarine::SDRMFormat{.drmFormat = fmt.drmFormat, .modifiers = {fmt.modifier}});
                continue;
            }

            it->modifiers.emplace_back(fmt.modifier);
        }

        munmap(formatTable, size);
    });

    wl_display_roundtrip(m_waylandState.display);

    if (!m_drmState.nodeName.empty()) {
        m_drmState.fd = open(m_drmState.nodeName.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (m_drmState.fd < 0) {
            g_logger->log(HT_LOG_ERROR, "zwp_linux_dmabuf_v1: Failed to open node {}", m_drmState.nodeName);
            return false;
        }

        g_logger->log(HT_LOG_DEBUG, "zwp_linux_dmabuf_v1: opened node {} with fd {}", m_drmState.nodeName, m_drmState.fd);
    }

    m_allocator = Aquamarine::CGBMAllocator::create(m_drmState.fd, g_waylandBackend->m_aqBackend);

    auto nullBackend = reinterpretPointerCast<Aquamarine::CNullBackend>(g_waylandBackend->m_aqBackend->getImplementations().at(0));

    nullBackend->setFormats(m_dmabufFormats);

    return true;
}

void CWaylandPlatform::setCursor(ePointerShape shape) {
    if (!m_waylandState.cursorShapeDev)
        return;

    wpCursorShapeDeviceV1Shape wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;

    switch (shape) {
        case HT_POINTER_ARROW: break;
        case HT_POINTER_POINTER: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER; break;
        case HT_POINTER_TEXT: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT; break;
        case HT_POINTER_RESIZE_NS: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE; break;
        case HT_POINTER_RESIZE_EW: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE; break;
        case HT_POINTER_RESIZE_NESW: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NESW_RESIZE; break;
        case HT_POINTER_RESIZE_NWSE: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NWSE_RESIZE; break;
        case HT_POINTER_MOVE: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE; break;
        case HT_POINTER_GRAB: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRAB; break;
        case HT_POINTER_GRABBING: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRABBING; break;
        case HT_POINTER_CROSSHAIR: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CROSSHAIR; break;
        case HT_POINTER_NOT_ALLOWED: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NOT_ALLOWED; break;
        case HT_POINTER_WAIT: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT; break;
        case HT_POINTER_PROGRESS: wlShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_PROGRESS; break;
        default: break;
    }

    m_waylandState.cursorShapeDev->sendSetShape(m_lastEnterSerial, wlShape);
}

void CWaylandPlatform::onKey(uint32_t keycode, bool state) {

    const auto HAS_IN_VEC = std::ranges::contains(m_waylandState.seatState.pressedKeys, keycode);

    if (state && HAS_IN_VEC) {
        g_logger->log(HT_LOG_ERROR, "Invalid key down event (key already pressed?)");
        return;
    } else if (!state && !HAS_IN_VEC) {
        g_logger->log(HT_LOG_ERROR, "Invalid key up event (stray release event?)");
        return;
    }

    if (state)
        m_waylandState.seatState.pressedKeys.emplace_back(keycode);
    else
        std::erase(m_waylandState.seatState.pressedKeys, keycode);

    // hold a ref: handlers can drop the last one, e.g. closing a popup
    const auto window = m_keyboardWindow.lock();
    if (!window)
        return;

    Input::SKeyboardKeyEvent e;
    e.down    = state;
    e.modMask = m_currentMods;

    if (state) {
        // no keymap, or it failed to compile
        if (!m_waylandState.seatState.xkbState)
            return;

        const auto SYM = xkb_state_key_get_one_sym(m_waylandState.seatState.xkbState, keycode + 8);

        if (SYM == XKB_KEY_Left || SYM == XKB_KEY_Right || SYM == XKB_KEY_Up || SYM == XKB_KEY_Down || SYM == XKB_KEY_Home || SYM == XKB_KEY_End || SYM == XKB_KEY_KP_Home ||
            SYM == XKB_KEY_KP_End) {
            // skip compose
            e.xkbKeysym = SYM;
            window->keyboardKey(e);
            m_waylandState.seatState.repeatKeyEvent = e;
            startRepeatTimer();
            return;
        }

        enum xkb_compose_status composeStatus = XKB_COMPOSE_NOTHING;
        if (m_waylandState.seatState.xkbComposeState) {
            xkb_compose_state_feed(m_waylandState.seatState.xkbComposeState, SYM);
            composeStatus = xkb_compose_state_get_status(m_waylandState.seatState.xkbComposeState);
        }

        // part of a sequence, what it types comes at the end
        if (composeStatus == XKB_COMPOSE_COMPOSING) {
            stopRepeatTimer();
            return;
        }

        const bool COMPOSED = composeStatus == XKB_COMPOSE_COMPOSED;

        // a compose sequence can be a whole string, and the length returned for it isn't limited to the buffer
        std::array<char, 256> buf = {};
        const int             LEN = COMPOSED ? xkb_compose_state_get_utf8(m_waylandState.seatState.xkbComposeState, buf.data(), buf.size()) /* nullbyte */ + 1 :
                                               xkb_keysym_to_utf8(SYM, buf.data(), buf.size()) /* already includes a nullbyte */;

        if (LEN > 1)
            e.utf8 = std::string{buf.data(), std::min(sc<size_t>(LEN - 1), buf.size() - 1)};
        else if (SYM == XKB_KEY_NoSymbol)
            return;

        e.xkbKeysym = SYM;
        window->keyboardKey(e);

        // modifiers don't repeat, and don't replace the key that does
        if (!xkb_keymap_key_repeats(m_waylandState.seatState.xkbKeymap, keycode + 8))
            return;

        m_waylandState.seatState.repeatKeyEvent = e;
        startRepeatTimer();

        return;

    } else if (m_waylandState.seatState.xkbComposeState && xkb_compose_state_get_status(m_waylandState.seatState.xkbComposeState) == XKB_COMPOSE_COMPOSED)
        xkb_compose_state_reset(m_waylandState.seatState.xkbComposeState);

    m_waylandState.seatState.repeatKeyEvent = e;
    window->keyboardKey(e);
    stopRepeatTimer();
}

void CWaylandPlatform::onKeyboardEnter(wl_proxy* surf, wl_array* keys) {
    resetKeyboardState();
    m_keyboardWindow = windowForSurf(surf);

    if (!keys || !keys->data)
        return;

    const auto KEY_COUNT = keys->size / sizeof(uint32_t);
    const auto KEYS      = sc<const uint32_t*>(keys->data);
    m_waylandState.seatState.pressedKeys.assign(KEYS, KEYS + KEY_COUNT);
}

void CWaylandPlatform::onKeyboardLeave() {
    m_keyboardWindow.reset();
    resetKeyboardState();
}

void CWaylandPlatform::onTouchDown(SP<IWaylandWindow> window, int32_t id, const Vector2D& local) {
    if (!window || m_touchId)
        return;

    m_touchId     = id;
    m_touchWindow = window;
    window->mouseEnter(local);
    window->mouseButton(Input::MOUSE_BUTTON_LEFT, true);
}

void CWaylandPlatform::onTouchMotion(int32_t id, const Vector2D& local) {
    if (id != m_touchId)
        return;

    if (const auto window = m_touchWindow.lock())
        window->mouseMove(local);
}

void CWaylandPlatform::onTouchUp(int32_t id) {
    if (id != m_touchId)
        return;

    onTouchCancel();
}

void CWaylandPlatform::onTouchCancel() {
    const auto window = m_touchWindow.lock();
    m_touchWindow.reset();
    m_touchId.reset();

    if (!window)
        return;

    // buttons act on press, so this release never clicks on a cancel, it only ends a drag
    window->mouseButton(Input::MOUSE_BUTTON_LEFT, false);
    window->mouseLeave();
}

void CWaylandPlatform::dispatchAxisFrame() {
    const auto FRAME = std::exchange(m_waylandState.axisFrame, {});

    // hold a ref: handlers can drop the last one, e.g. closing a popup
    const auto window = m_currentWindow.lock();
    if (!window)
        return;

    const auto dispatch = [&](Input::eAxisAxis axis, double delta, double value120, bool stop) {
        if (delta != 0 || value120 != 0)
            window->mouseAxis({.axis = axis, .delta = sc<float>(delta), .value120 = sc<int32_t>(value120), .source = FRAME.source, .timeMs = FRAME.timeMs});

        if (stop)
            window->mouseAxis({.axis = axis, .source = FRAME.source, .stop = true, .timeMs = FRAME.timeMs});
    };

    dispatch(Input::AXIS_AXIS_HORIZONTAL, FRAME.delta.x, FRAME.value120.x, FRAME.stopX);
    dispatch(Input::AXIS_AXIS_VERTICAL, FRAME.delta.y, FRAME.value120.y, FRAME.stopY);
}

uint32_t CWaylandPlatform::inputSerial() const {
    return m_lastInputSerial ? m_lastInputSerial : m_lastEnterSerial;
}

void CWaylandPlatform::resetKeyboardState() {
    stopRepeatTimer();

    m_waylandState.seatState.pressedKeys.clear();
    m_waylandState.seatState.repeatKeyEvent = {.down = false};
    m_waylandState.seatState.currentLayer   = 0;
    m_currentMods                           = 0;

    if (m_waylandState.seatState.xkbState)
        xkb_state_update_mask(m_waylandState.seatState.xkbState, 0, 0, 0, 0, 0, 0);
    if (m_waylandState.seatState.xkbComposeState)
        xkb_compose_state_reset(m_waylandState.seatState.xkbComposeState);
}

void CWaylandPlatform::onRepeatTimerFire() {
    const auto window = m_keyboardWindow.lock();
    if (!window)
        return;

    window->keyboardKey(m_waylandState.seatState.repeatKeyEvent);

    // add a repeat timer
    m_waylandState.seatState.repeatTimer =
        g_backend->addTimer(std::chrono::milliseconds(1000 / m_waylandState.seatState.repeatRate), [this](ASP<CTimer> self, void*) { onRepeatTimerFire(); }, nullptr);
}

void CWaylandPlatform::startRepeatTimer() {
    if (m_waylandState.seatState.repeatDelay == 0 || m_waylandState.seatState.repeatRate == 0)
        return;

    if (m_waylandState.seatState.repeatTimer)
        m_waylandState.seatState.repeatTimer->cancel();

    m_waylandState.seatState.repeatKeyEvent.repeat = true;

    m_waylandState.seatState.repeatTimer =
        g_backend->addTimer(std::chrono::milliseconds(m_waylandState.seatState.repeatDelay), [this](ASP<CTimer> self, void*) { onRepeatTimerFire(); }, nullptr);
}

void CWaylandPlatform::stopRepeatTimer() {
    if (m_waylandState.seatState.repeatTimer)
        m_waylandState.seatState.repeatTimer->cancel();
    m_waylandState.seatState.repeatTimer.reset();
}

SP<CWaylandSessionLockState> CWaylandPlatform::aquireSessionLock() {
    if (m_sessionLockState)
        return m_sessionLockState.lock();

    auto sessionLock = makeShared<CWaylandSessionLockState>(makeShared<CCExtSessionLockV1>(m_waylandState.sessionLock->sendLock()));

    // roundtrip in case the compositor sends `finished` right away
    wl_display_roundtrip(m_waylandState.display);

    m_sessionLockState = sessionLock;

    return sessionLock;
}

std::expected<SP<IScreencopySession>, eScreencopyError> CWaylandPlatform::createScreencopySession(const SP<IOutput>& output, const SScreencopyOptions& options) {
    if (!m_waylandState.captureSourceMgr || !m_waylandState.copyCaptureMgr || !m_allocator) {
        g_logger->log(HT_LOG_ERROR, "No screencopy support. Does your compositor support ext-image-copy-capture?");
        return std::unexpected(SCREENCOPY_ERROR_UNSUPPORTED);
    }

    // the app might be holding on to a removed one
    const auto OUTPUT = output ? outputForHandle(output->handle()).lock() : nullptr;
    if (!OUTPUT)
        return std::unexpected(SCREENCOPY_ERROR_FAILED);

    const auto SOURCE = makeShared<CCExtImageCaptureSourceV1>(m_waylandState.captureSourceMgr->sendCreateSource(OUTPUT->m_wlOutput->resource()));
    const auto FLAGS  = options.cursor ? EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS : sc<extImageCopyCaptureManagerV1Options>(0);
    const auto SESSION =
        CWaylandScreencopySession::create(SOURCE, makeShared<CCExtImageCopyCaptureSessionV1>(m_waylandState.copyCaptureMgr->sendCreateSession(SOURCE->resource(), FLAGS)));

    std::erase_if(m_screencopySessions, [](const auto& s) { return !s; });
    m_screencopySessions.emplace_back(SESSION);

    return SESSION;
}

std::expected<SP<IIdleNotification>, eIdleError> CWaylandPlatform::createIdleNotification(const TimerDuration& timeout, const SIdleNotificationOptions& options) {
    if (!m_waylandState.idleNotifier) {
        g_logger->log(HT_LOG_ERROR, "No idle notification support. Does your compositor support ext-idle-notify?");
        return std::unexpected(IDLE_ERROR_UNSUPPORTED);
    }

    // get_input_idle_notification is v2
    if (options.ignoreInhibitors && m_waylandState.idleNotifier->version() < 2) {
        g_logger->log(HT_LOG_ERROR, "Idle notifications ignoring inhibitors need ext-idle-notify v2");
        return std::unexpected(IDLE_ERROR_UNSUPPORTED);
    }

    const auto MS   = sc<uint32_t>(std::clamp<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(timeout).count(), 0, UINT32_MAX));
    const auto SEAT = m_waylandState.seat->resource();
    const auto WL_NOTIFICATION =
        options.ignoreInhibitors ? m_waylandState.idleNotifier->sendGetInputIdleNotification(MS, SEAT) : m_waylandState.idleNotifier->sendGetIdleNotification(MS, SEAT);
    const auto NOTIFICATION = makeShared<CWaylandIdleNotification>(makeShared<CCExtIdleNotificationV1>(WL_NOTIFICATION));

    std::erase_if(m_idleNotifications, [](const auto& n) { return !n; });
    m_idleNotifications.emplace_back(NOTIFICATION);

    return NOTIFICATION;
}

std::expected<SP<IForeignToplevelWatcher>, eForeignToplevelError> CWaylandPlatform::createForeignToplevelWatcher() {
    if (!m_waylandState.foreignToplevelMgrName) {
        g_logger->log(HT_LOG_ERROR, "No foreign toplevel support. Does your compositor support wlr-foreign-toplevel-management?");
        return std::unexpected(FOREIGN_TOPLEVEL_ERROR_UNSUPPORTED);
    }

    // v1 has everything we look at
    const auto MANAGER = rc<wl_proxy*>(
        wl_registry_bind(rc<wl_registry*>(m_waylandState.registry->resource()), *m_waylandState.foreignToplevelMgrName, &zwlr_foreign_toplevel_manager_v1_interface, 1));
    const auto WATCHER = makeShared<CWaylandForeignToplevelWatcher>(makeShared<CCZwlrForeignToplevelManagerV1>(MANAGER));

    std::erase_if(m_foreignToplevelWatchers, [](const auto& w) { return !w; });
    m_foreignToplevelWatchers.emplace_back(WATCHER);

    return WATCHER;
}

SP<Aquamarine::IBuffer> CWaylandPlatform::allocateCaptureBuffer(const Vector2D& size, const Aquamarine::SDRMFormat& format) {
    if (!m_captureAqBackend) {
        Aquamarine::SBackendOptions options{};
        options.logConnection = g_logger->m_aqLoggerConnection;

        Aquamarine::SBackendImplementationOptions implementation;
        implementation.backendType = Aquamarine::eBackendType::AQ_BACKEND_NULL;

        m_captureAqBackend = Aquamarine::CBackend::create({implementation}, options);
    }

    const auto IMPL = m_captureAqBackend->getImplementations().at(0);
    reinterpretPointerCast<Aquamarine::CNullBackend>(IMPL)->setFormats({format});

    const auto SWAPCHAIN = Aquamarine::CSwapchain::create(m_allocator, IMPL);
    if (!SWAPCHAIN->reconfigure({.length = 1, .size = size, .format = format.drmFormat}))
        return nullptr;

    return SWAPCHAIN->next(nullptr);
}

bool CWaylandPlatform::isOurDevice(dev_t device) const {
    drmDevice *ours = nullptr, *other = nullptr;

    const bool EQUAL = drmGetDevice2(m_drmState.fd, 0, &ours) == 0 && drmGetDeviceFromDevId(device, 0, &other) == 0 && drmDevicesEqual(ours, other);

    drmFreeDevice(&ours);
    drmFreeDevice(&other);

    return EQUAL;
}
