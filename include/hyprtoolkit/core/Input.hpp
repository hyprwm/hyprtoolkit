#pragma once

#include <cstdint>
#include <string>

#include <hyprutils/math/Vector2D.hpp>

namespace Hyprtoolkit::Input {
    enum eMouseButton : uint8_t {
        MOUSE_BUTTON_UNKNOWN,
        MOUSE_BUTTON_LEFT,
        MOUSE_BUTTON_RIGHT,
        MOUSE_BUTTON_MIDDLE,
        // side buttons, for navigation
        MOUSE_BUTTON_BACK,
        MOUSE_BUTTON_FORWARD,
    };

    struct SMouseButtonEvent {
        eMouseButton              button = MOUSE_BUTTON_UNKNOWN;
        bool                      down   = true;
        Hyprutils::Math::Vector2D local;
        uint32_t                  modMask    = 0; // eKeyboardModifier
        uint32_t                  clickCount = 1; // 2 for a double click, 3 for a triple click...
    };

    enum eAxisAxis : uint8_t {
        AXIS_AXIS_HORIZONTAL,
        AXIS_AXIS_VERTICAL,
    };

    enum eAxisSource : uint8_t {
        AXIS_SOURCE_UNKNOWN,
        AXIS_SOURCE_WHEEL,
        AXIS_SOURCE_FINGER,
        AXIS_SOURCE_CONTINUOUS,
        AXIS_SOURCE_WHEEL_TILT,
    };

    struct SAxisEvent {
        eAxisAxis   axis     = AXIS_AXIS_VERTICAL;
        float       delta    = 0.F;
        int32_t     value120 = 0; // wheel steps, 120 per notch. 0 if not known
        eAxisSource source   = AXIS_SOURCE_UNKNOWN;
        bool        stop     = false; // the fingers were lifted, there's no delta. Not sent to setMouseAxis() and setMouseAxis2()
        uint32_t    timeMs   = 0;     // only good for comparing with other events
    };

    enum eKeyboardModifier : uint8_t {
        HT_MODIFIER_SHIFT = (1 << 0),
        HT_MODIFIER_CAPS  = (1 << 1),
        HT_MODIFIER_CTRL  = (1 << 2),
        HT_MODIFIER_ALT   = (1 << 3),
        HT_MODIFIER_MOD2  = (1 << 4),
        HT_MODIFIER_MOD3  = (1 << 5),
        HT_MODIFIER_META  = (1 << 6),
        HT_MODIFIER_MOD5  = (1 << 7),

        HT_MODIFIER_CTRL_SHIFT = HT_MODIFIER_CTRL | HT_MODIFIER_SHIFT,
    };

    struct SKeyboardKeyEvent {
        uint32_t    xkbKeysym = 0;
        bool        down      = true;
        bool        repeat    = false;
        std::string utf8      = "";
        uint32_t    modMask   = 0; // eKeyboardModifier
    };

    struct STouchEvent {
        int32_t                   id = 0;
        Hyprutils::Math::Vector2D local;
        uint32_t                  timeMs = 0;
    };
}
