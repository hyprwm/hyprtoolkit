#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/element/Checkbox.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include <hyprutils/memory/SharedPtr.hpp>

#include <chrono>
#include <format>
#include <print>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;
using namespace std::chrono_literals;

#define SP CSharedPointer
#define WP CWeakPointer

static SP<IBackend>          backend;
static SP<IIdleNotification> notification, inputNotification;
static SP<CTextElement>      status;

static void                  updateStatus() {
    const auto STATE = [](const SP<IIdleNotification>& n) -> std::string {
        if (!n)
            return "unsupported";

        return n->idle() ? "IDLE" : "active";
    };

    status->rebuild()->text(std::format("idle: {}\ninput idle (ignores inhibitors): {}", STATE(notification), STATE(inputNotification)))->commence();
}

static SP<IIdleNotification> makeNotification(const SIdleNotificationOptions& options) {
    auto n = backend->createIdleNotification(5s, options);
    if (!n) {
        std::println("couldn't create an idle notification, ignoreInhibitors: {}", options.ignoreInhibitors);
        return nullptr;
    }

    (*n)->m_events.idled.listenStatic(updateStatus);
    (*n)->m_events.resumed.listenStatic(updateStatus);
    return *n;
}

// stop touching anything for 5s. with the inhibitor on and the window visible, only the input idle should turn IDLE.
int main(int argc, char** argv) {
    backend = IBackend::create();

    auto window = CWindowBuilder::begin()->preferredSize({440, 160})->appTitle("idle test")->appClass("hyprtoolkit-idle")->commence();

    window->m_rootElement->addChild(CRectangleBuilder::begin()->color([] { return CHyprColor{0.1F, 0.1F, 0.1F}; })->commence());

    auto layout = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->gap(10)->commence();
    window->m_rootElement->addChild(layout);

    status = CTextBuilder::begin()->color([] { return CHyprColor{0.9F, 0.9F, 0.9F}; })->commence();
    layout->addChild(status);

    layout->addChild(CCheckboxBuilder::begin()
                         ->label("inhibit idle")
                         ->onToggled([window = WP<IWindow>{window}](SP<CCheckboxElement>, bool toggled) {
                             if (const auto w = window.lock())
                                 w->setIdleInhibit(toggled);
                         })
                         ->commence());

    notification      = makeNotification({});
    inputNotification = makeNotification({.ignoreInhibitors = true});
    updateStatus();

    window->m_events.closeRequest.listenStatic([w = WP<IWindow>{window}] {
        w->close();
        backend->destroy();
    });

    window->open();
    backend->enterLoop();
    return 0;
}
