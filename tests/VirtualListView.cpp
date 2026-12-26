#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/VirtualListView.hpp>

#include <hyprutils/memory/SharedPtr.hpp>

#include <deque>
#include <format>
#include <string>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;

#define SP CSharedPointer

// a chat: lots of messages of any length, older ones loaded when scrolled to the top, new ones following at the bottom

static SP<IBackend>                backend;
static SP<CVirtualListViewElement> list;
static std::deque<std::string>     messages;
static size_t                      oldestLoaded = 0;
static size_t                      newest       = 0;

static std::string                 makeMessage(size_t n) {
    std::string text = std::format("<b>Message {}</b>\n", n);
    for (size_t i = 0; i < (n * 7) % 40 + 1; ++i) {
        text += "lorem ipsum ";
    }
    return text;
}

static SP<IElement> makeRow(size_t index) {
    auto row = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})->commence();
    row->setMargin(4);

    auto bubble = CRectangleBuilder::begin()
                      ->color([] { return CHyprColor{0.2F, 0.2F, 0.25F}; })
                      ->rounding(8)
                      ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})
                      ->commence();

    auto text = CTextBuilder::begin()
                    ->text(std::string{messages.at(index)})
                    ->color([] { return CHyprColor{0.9F, 0.9F, 0.9F}; })
                    ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})
                    ->commence();
    text->setMargin(6);

    bubble->addChild(text);
    row->addChild(bubble);
    return row;
}

static void loadOlder() {
    if (oldestLoaded == 0)
        return;

    const size_t COUNT = std::min<size_t>(50, oldestLoaded);
    for (size_t i = 0; i < COUNT; ++i) {
        messages.push_front(makeMessage(--oldestLoaded));
    }

    if (list)
        list->insertItems(0, COUNT);
}

int main(int argc, char** argv, char** envp) {
    backend = IBackend::create();

    oldestLoaded = 100000;
    newest       = oldestLoaded;
    loadOlder();

    auto window = CWindowBuilder::begin()->preferredSize({640, 720})->appTitle("Virtual list")->appClass("hyprtoolkit")->commence();
    window->m_rootElement->addChild(CRectangleBuilder::begin()->color([] { return CHyprColor{0.1F, 0.1F, 0.1F}; })->commence());

    auto layout = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->gap(4)->commence();
    layout->setMargin(8);

    list = CVirtualListViewBuilder::begin()
               ->itemCount(messages.size())
               ->estimatedItemHeight(60)
               ->anchorToEnd(true)
               ->itemFactory(makeRow)
               ->onVisibleRangeChanged([](SP<CVirtualListViewElement>, size_t first, size_t) {
                   if (first == 0)
                       loadOlder();
               })
               ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
               ->commence();
    list->setGrow(true);

    auto buttons = CRowLayoutBuilder::begin()->gap(4)->commence();
    buttons->addChild(CButtonBuilder::begin()
                          ->label("Send")
                          ->onMainClick([](SP<CButtonElement>) {
                              messages.push_back(makeMessage(newest++));
                              list->insertItems(list->itemCount(), 1);
                          })
                          ->commence());
    buttons->addChild(CButtonBuilder::begin()->label("To the end")->onMainClick([](SP<CButtonElement>) { list->scrollToEnd(); })->commence());

    layout->addChild(list);
    layout->addChild(buttons);
    window->m_rootElement->addChild(layout);

    window->m_events.closeRequest.listenStatic([] { backend->destroy(); });
    window->open();

    backend->enterLoop();

    return 0;
}
