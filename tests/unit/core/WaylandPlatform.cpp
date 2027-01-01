#include <gtest/gtest.h>

#include <array>
#include <format>
#include <vector>

#include <core/platforms/WaylandPlatform.hpp>
#include <hyprtoolkit/element/Textbox.hpp>
#include <window/WaylandWindow.hpp>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(WaylandPlatform, homeEndReachTextbox) {
    Tests::Tricks::createBackendSupport();

    CWaylandPlatform platform;
    auto&            seat = platform.m_waylandState.seatState;
    seat.repeatRate       = 0;
    seat.xkbContext       = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ASSERT_NE(seat.xkbContext, nullptr);

    const xkb_rule_names names = {.layout = "us"};
    seat.xkbKeymap             = xkb_keymap_new_from_names(seat.xkbContext, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    ASSERT_NE(seat.xkbKeymap, nullptr);
    seat.xkbState = xkb_state_new(seat.xkbKeymap);
    ASSERT_NE(seat.xkbState, nullptr);

    auto       window = makeShared<CWaylandWindow>(SWindowCreationData{});

    const auto TEXT_CONTENT = "should not change";

    auto       textbox        = CTextboxBuilder::begin()->defaultText(TEXT_CONTENT)->multiline(false)->commence();
    window->m_keyboardFocus   = textbox;
    platform.m_keyboardWindow = window;

    size_t keyPresses = 0;
    window->m_events.keyboardKey.listenStatic([&](Input::SKeyboardKeyEvent e) {
        if (!e.down)
            return;
        ++keyPresses;
        EXPECT_TRUE(e.utf8.empty());
    });

    const std::array<const char*, 4> keys = {"END", "HOME", "KP1", "KP7"};
    for (size_t i = 0; i < keys.size(); ++i) {
        SCOPED_TRACE(keys[i]);
        const auto keycode = xkb_keymap_key_by_name(seat.xkbKeymap, keys[i]);
        ASSERT_NE(keycode, XKB_KEYCODE_INVALID);

        const int XKB_WAYLAND_KEYCODE_DIFF = 8;

        platform.onKey(keycode - XKB_WAYLAND_KEYCODE_DIFF, true);
        EXPECT_EQ(keyPresses, i + 1);
        // The test alternates between END and HOME
        const auto expectedPosition = i % 2 == 0 ? textbox->currentText().size() : 0;
        EXPECT_EQ(textbox->cursorPos(), expectedPosition);
        EXPECT_EQ(seat.repeatKeyEvent.xkbKeysym, xkb_state_key_get_one_sym(seat.xkbState, keycode));
        EXPECT_EQ(textbox->currentText(), TEXT_CONTENT);
        platform.onKey(keycode - XKB_WAYLAND_KEYCODE_DIFF, false);
        EXPECT_TRUE(seat.pressedKeys.empty());
    }
}

TEST(WaylandPlatform, composeOnlyTypesTheResult) {
    Tests::Tricks::createBackendSupport();

    CWaylandPlatform platform;
    auto&            seat = platform.m_waylandState.seatState;
    seat.repeatRate       = 0;
    seat.xkbContext       = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ASSERT_NE(seat.xkbContext, nullptr);

    const xkb_rule_names names = {.layout = "us", .options = "compose:ralt"};
    seat.xkbKeymap             = xkb_keymap_new_from_names(seat.xkbContext, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    ASSERT_NE(seat.xkbKeymap, nullptr);
    seat.xkbState = xkb_state_new(seat.xkbKeymap);
    ASSERT_NE(seat.xkbState, nullptr);

    // the second result is longer than any single keysym
    const std::string LONG_RESULT(64, 'x');
    const auto        COMPOSE = std::format("<Multi_key> <o> <c> : \"©\"\n<Multi_key> <l> : \"{}\"\n", LONG_RESULT);
    const auto        TABLE   = xkb_compose_table_new_from_buffer(seat.xkbContext, COMPOSE.c_str(), COMPOSE.size(), "C", XKB_COMPOSE_FORMAT_TEXT_V1, XKB_COMPOSE_COMPILE_NO_FLAGS);
    ASSERT_NE(TABLE, nullptr);
    seat.xkbComposeState = xkb_compose_state_new(TABLE, XKB_COMPOSE_STATE_NO_FLAGS);
    xkb_compose_table_unref(TABLE);

    auto window               = makeShared<CWaylandWindow>(SWindowCreationData{});
    auto textbox              = CTextboxBuilder::begin()->commence();
    window->m_keyboardFocus   = textbox;
    platform.m_keyboardWindow = window;

    const auto type = [&](const std::vector<const char*>& keys) {
        for (const auto& key : keys) {
            const auto keycode = xkb_keymap_key_by_name(seat.xkbKeymap, key) - 8;
            platform.onKey(keycode, true);
            platform.onKey(keycode, false);
        }
    };

    type({"RALT", "AD09", "AB03"}); // compose, o, c
    EXPECT_EQ(textbox->currentText(), "©");

    type({"AD09"});
    EXPECT_EQ(textbox->currentText(), "©o");

    textbox->setText("");
    type({"RALT", "AC09"}); // compose, l
    EXPECT_EQ(textbox->currentText(), LONG_RESULT);
}

TEST(WaylandPlatform, keysWithoutTextReachTheWindow) {
    Tests::Tricks::createBackendSupport();

    CWaylandPlatform platform;
    auto&            seat = platform.m_waylandState.seatState;
    seat.repeatRate       = 0;
    seat.xkbContext       = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ASSERT_NE(seat.xkbContext, nullptr);

    const xkb_rule_names names = {.layout = "us"};
    seat.xkbKeymap             = xkb_keymap_new_from_names(seat.xkbContext, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    ASSERT_NE(seat.xkbKeymap, nullptr);
    seat.xkbState = xkb_state_new(seat.xkbKeymap);
    ASSERT_NE(seat.xkbState, nullptr);

    auto window               = makeShared<CWaylandWindow>(SWindowCreationData{});
    auto textbox              = CTextboxBuilder::begin()->defaultText("abc")->commence();
    window->m_keyboardFocus   = textbox;
    platform.m_keyboardWindow = window;

    std::vector<uint32_t> pressed;
    window->m_events.keyboardKey.listenStatic([&pressed](Input::SKeyboardKeyEvent e) {
        if (!e.down)
            return;

        EXPECT_TRUE(e.utf8.empty());
        pressed.emplace_back(e.xkbKeysym);
    });

    const auto press = [&](const char* key) { platform.onKey(xkb_keymap_key_by_name(seat.xkbKeymap, key) - 8, true); };

    press("FK05");
    press("PGUP");
    EXPECT_EQ(seat.repeatKeyEvent.xkbKeysym, XKB_KEY_Prior);

    press("LFSH");
    EXPECT_EQ(seat.repeatKeyEvent.xkbKeysym, XKB_KEY_Prior);

    EXPECT_EQ(pressed, (std::vector<uint32_t>{XKB_KEY_F5, XKB_KEY_Prior, XKB_KEY_Shift_L}));
    EXPECT_EQ(textbox->currentText(), "abc");
}

TEST(WaylandPlatform, keysWithoutKeymapAreIgnored) {
    Tests::Tricks::createBackendSupport();

    CWaylandPlatform platform;
    auto             window   = makeShared<CWaylandWindow>(SWindowCreationData{});
    platform.m_keyboardWindow = window;

    size_t presses = 0;
    window->m_events.keyboardKey.listenStatic([&presses](Input::SKeyboardKeyEvent e) {
        if (e.down)
            ++presses;
    });

    platform.onKey(30, true);
    EXPECT_EQ(platform.m_waylandState.seatState.pressedKeys, std::vector<uint32_t>({30}));
    platform.onKey(30, false);
    EXPECT_TRUE(platform.m_waylandState.seatState.pressedKeys.empty());

    EXPECT_EQ(presses, 0);
}

TEST(WaylandPlatform, keyboardEnterReplacesPressedKeys) {
    CWaylandPlatform platform;

    platform.m_waylandState.seatState.pressedKeys  = {1, 2, 3};
    platform.m_waylandState.seatState.currentLayer = 2;
    platform.m_currentMods                         = Input::HT_MODIFIER_CTRL;

    std::array<uint32_t, 2> keysData = {28, 42};
    wl_array                keys     = {
        .size  = keysData.size() * sizeof(uint32_t),
        .alloc = keysData.size() * sizeof(uint32_t),
        .data  = keysData.data(),
    };

    platform.onKeyboardEnter(nullptr, &keys);

    EXPECT_EQ(platform.m_waylandState.seatState.pressedKeys, std::vector<uint32_t>({28, 42}));
    EXPECT_EQ(platform.m_waylandState.seatState.currentLayer, 0);
    EXPECT_EQ(platform.m_currentMods, 0);
}

class CAxisRecorder : public CWaylandWindow {
  public:
    CAxisRecorder() : CWaylandWindow(SWindowCreationData{}) {
        ;
    }

    void mouseAxis(const Input::SAxisEvent& e) override {
        m_events.emplace_back(e);
    }

    std::vector<Input::SAxisEvent> m_events;
};

TEST(WaylandPlatform, axisFrameForwardsWheelSteps) {
    Tests::Tricks::createBackendSupport();

    CWaylandPlatform platform;
    auto             window  = makeShared<CAxisRecorder>();
    platform.m_currentWindow = window;

    // one notch down on a wheel, horizontal untouched
    platform.m_waylandState.axisFrame = {
        .delta    = {0, 15},
        .value120 = {0, 120},
        .source   = Input::AXIS_SOURCE_WHEEL,
    };
    platform.dispatchAxisFrame();

    ASSERT_EQ(window->m_events.size(), 1);
    EXPECT_EQ(window->m_events[0].axis, Input::AXIS_AXIS_VERTICAL);
    EXPECT_FLOAT_EQ(window->m_events[0].delta, 15.F);
    EXPECT_EQ(window->m_events[0].value120, 120);
    EXPECT_EQ(window->m_events[0].source, Input::AXIS_SOURCE_WHEEL);

    // the next frame starts clean
    EXPECT_EQ(platform.m_waylandState.axisFrame.value120, Vector2D{});
    EXPECT_EQ(platform.m_waylandState.axisFrame.source, Input::AXIS_SOURCE_UNKNOWN);
}

TEST(WaylandPlatform, axisFrameForwardsStops) {
    Tests::Tricks::createBackendSupport();

    CWaylandPlatform platform;
    auto             window  = makeShared<CAxisRecorder>();
    platform.m_currentWindow = window;

    // fingers lifted, which comes with no delta
    platform.m_waylandState.axisFrame = {.source = Input::AXIS_SOURCE_FINGER, .stopY = true, .timeMs = 1234};
    platform.dispatchAxisFrame();

    ASSERT_EQ(window->m_events.size(), 1);
    EXPECT_EQ(window->m_events[0].axis, Input::AXIS_AXIS_VERTICAL);
    EXPECT_EQ(window->m_events[0].source, Input::AXIS_SOURCE_FINGER);
    EXPECT_EQ(window->m_events[0].timeMs, 1234);
    EXPECT_TRUE(window->m_events[0].stop);
}

TEST(WaylandPlatform, keyboardLeaveClearsKeyboardState) {
    CWaylandPlatform platform;

    platform.m_waylandState.seatState.pressedKeys    = {28};
    platform.m_waylandState.seatState.currentLayer   = 2;
    platform.m_waylandState.seatState.repeatKeyEvent = {
        .xkbKeysym = XKB_KEY_Return,
        .down      = true,
        .repeat    = true,
    };
    platform.m_currentMods = Input::HT_MODIFIER_SHIFT;

    platform.onKeyboardLeave();

    EXPECT_TRUE(platform.m_waylandState.seatState.pressedKeys.empty());
    EXPECT_EQ(platform.m_waylandState.seatState.currentLayer, 0);
    EXPECT_FALSE(platform.m_waylandState.seatState.repeatKeyEvent.down);
    EXPECT_FALSE(platform.m_waylandState.seatState.repeatKeyEvent.repeat);
    EXPECT_EQ(platform.m_waylandState.seatState.repeatKeyEvent.xkbKeysym, 0);
    EXPECT_EQ(platform.m_currentMods, 0);
}
