#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/window/Window.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include <hyprutils/memory/SharedPtr.hpp>

#include <array>
#include <string_view>

using namespace Hyprutils::Memory;
using namespace Hyprutils::Math;
using namespace Hyprtoolkit;

#define SP CSharedPointer
#define WP CWeakPointer

constexpr size_t COLUMNS      = 4;
constexpr float  CELL_PADDING = 6;

// different widths, so some of them have to wrap when the window is narrow
constexpr std::array<std::string_view, 12> TEXTS = {
    "Short",
    "A bit longer text",
    "3.4 GiB / 16.0 GiB",
    "x",
    "This one is quite a bit longer than the others and wraps early",
    "42 °C",
    "Medium sized text",
    "Another rather long piece of text, to wrap a couple of times",
    "1 234 RPM",
    "Text",
    "Somewhat longer text here",
    "The last cell, with a few more words in it",
};

static SP<IBackend> backend;

static SP<IElement> cell(std::string_view text) {
    // the 1px gaps around cells show what's behind them as the borders
    const auto BACKGROUND = CRectangleBuilder::begin()
                                ->color([] { return CHyprColor{0.12F, 0.12F, 0.12F}; })
                                ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F / COLUMNS, 1.F}})
                                ->commence();

    const auto TEXT = CTextBuilder::begin()
                          ->text(std::string{text})
                          ->noEllipsize(true)
                          ->color([] { return CHyprColor{0.9F, 0.9F, 0.9F}; })
                          ->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})
                          ->commence();

    TEXT->setMargin(CELL_PADDING);
    BACKGROUND->addChild(TEXT);
    return BACKGROUND;
}

int main() {
    backend = IBackend::create();

    auto window = CWindowBuilder::begin()->preferredSize({640, 360})->appTitle("Text grid")->appClass("hyprtoolkit-text-grid")->commence();

    window->m_rootElement->addChild(CRectangleBuilder::begin()->color([] { return CHyprColor{0.05F, 0.05F, 0.05F}; })->commence());

    const auto BORDERS =
        CRectangleBuilder::begin()->color([] { return CHyprColor{0.6F, 0.6F, 0.6F}; })->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})->commence();

    const auto GRID = CColumnLayoutBuilder::begin()->gap(1)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})->commence();
    GRID->setMargin(1);

    SP<CRowLayoutElement> row;
    for (size_t i = 0; i < TEXTS.size(); ++i) {
        if (i % COLUMNS == 0) {
            row = CRowLayoutBuilder::begin()->gap(1)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1.F, 1.F}})->commence();
            GRID->addChild(row);
        }

        row->addChild(cell(TEXTS[i]));
    }

    BORDERS->addChild(GRID);
    window->m_rootElement->addChild(BORDERS);

    window->m_events.closeRequest.listenStatic([w = WP<IWindow>{window}] {
        w->close();
        backend->destroy();
    });

    window->open();
    backend->enterLoop();

    return 0;
}
