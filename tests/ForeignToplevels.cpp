#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include <hyprutils/memory/SharedPtr.hpp>

#include <format>
#include <print>
#include <vector>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;

#define SP CSharedPointer
#define WP CWeakPointer

static SP<IBackend>                      backend;
static SP<IForeignToplevelWatcher>       watcher;
static std::vector<SP<IForeignToplevel>> toplevels;
static SP<CTextElement>                  list;

static void                              updateList() {
    std::string text;

    for (const auto& t : toplevels) {
        text += std::format("{} {} — {}\n", t->activated() ? "●" : "○", t->appId().empty() ? "(no app id)" : t->appId(), t->title());
    }

    list->rebuild()->text(text.empty() ? "no windows" : std::move(text))->commence();
}

static void onAdded(SP<IForeignToplevel> toplevel) {
    toplevels.emplace_back(toplevel);

    toplevel->m_events.changed.listenStatic(updateList);
    toplevel->m_events.closed.listenStatic([weak = WP<IForeignToplevel>{toplevel}] {
        std::erase_if(toplevels, [&weak](const auto& t) { return t == weak.lock(); });
        updateList();
    });

    updateList();
}

// focus other windows, open and close some. ● is the focused one.
int main(int argc, char** argv) {
    backend = IBackend::create();

    auto window = CWindowBuilder::begin()->preferredSize({600, 400})->appTitle("foreign toplevels test")->appClass("hyprtoolkit-toplevels")->commence();

    window->m_rootElement->addChild(CRectangleBuilder::begin()->color([] { return CHyprColor{0.1F, 0.1F, 0.1F}; })->commence());

    auto layout = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    layout->setMargin(10);
    window->m_rootElement->addChild(layout);

    list = CTextBuilder::begin()->markup(false)->color([] { return CHyprColor{0.9F, 0.9F, 0.9F}; })->commence();
    layout->addChild(list);

    auto created = backend->createForeignToplevelWatcher();
    if (!created) {
        std::println("couldn't watch toplevels");
        return 1;
    }

    watcher = *created;
    watcher->m_events.added.listenStatic(onAdded);
    updateList();

    window->m_events.closeRequest.listenStatic([w = WP<IWindow>{window}] {
        w->close();
        backend->destroy();
    });

    window->open();
    backend->enterLoop();
    return 0;
}
