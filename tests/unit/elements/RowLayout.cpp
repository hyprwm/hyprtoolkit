#include <gtest/gtest.h>

#include <cmath>

#include <element/rowLayout/RowLayout.hpp>
#include <element/text/Text.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include "../tricks/Tricks.hpp"
#include "element/Element.hpp"
#include "layout/Positioner.hpp"

using namespace Hyprtoolkit;

TEST(Element, rowLayoutRebuild) {
    const auto layout  = CRowLayoutBuilder::begin()->gap(2)->commence();
    const auto element = SP<IElement>{layout};
    layout->addChild(CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence());
    layout->addChild(CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence());

    EXPECT_EQ(element->preferredSize({100, 100}), Hyprutils::Math::Vector2D(22, 10));

    const auto rebuilt = layout->rebuild()->gap(8)->commence();

    EXPECT_EQ(rebuilt, layout);
    EXPECT_EQ(element->preferredSize({100, 100}), Hyprutils::Math::Vector2D(28, 10));
}

TEST(Element, percentChildrenAreMeasuredInTheirShare) {
    Tests::Tricks::createBackendSupport();

    constexpr float                 MARGIN = 5;
    const auto                      SIZE   = [] { return CDynamicSize{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {0.5, 1.0}}; };
    const std::vector<SP<IElement>> CELLS  = {
        CColumnLayoutBuilder::begin()->size(SIZE())->commence(),
        CRowLayoutBuilder::begin()->size(SIZE())->commence(),
        CNullBuilder::begin()->size(SIZE())->commence(),
    };

    for (const auto& cell : CELLS) {
        const auto TEXT = CTextBuilder::begin()->text("Hello World Foo Bar Baz")->noEllipsize(true)->commence();
        cell->setMargin(MARGIN);
        cell->addChild(TEXT);

        // half of the parent fits the text, but not inside the margin
        const auto NATURAL = TEXT->preferredSize({0, 0}).value();
        const auto PARENT  = Hyprutils::Math::Vector2D{(NATURAL.x + 1) * 2, NATURAL.y * 10};

        // like a layout measures what's in it
        const auto MEASURED = cell->preferredSize(PARENT, false).value();
        EXPECT_LE(MEASURED.x, PARENT.x / 2);
        EXPECT_GT(MEASURED.y, NATURAL.y + MARGIN * 2);
    }
}

TEST(Element, percentChildrenShareWhatTheGapsLeave) {
    Tests::Tricks::createBackendSupport();

    constexpr size_t GAP  = 10;
    const auto       HALF = [] { return CDynamicSize{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {0.5, 1.0}}; };

    const auto       row   = CRowLayoutBuilder::begin()->gap(GAP)->commence();
    const auto       FIRST = CNullBuilder::begin()->size(HALF())->commence();
    const auto       LAST  = CNullBuilder::begin()->size(HALF())->commence();
    row->addChild(FIRST);
    row->addChild(LAST);

    // neither is squeezed to make room for the gap
    g_positioner->position(row, {0, 0, 100, 10});
    EXPECT_EQ(FIRST->impl->position, Hyprutils::Math::CBox(0, 0, 45, 10));
    EXPECT_EQ(LAST->impl->position, Hyprutils::Math::CBox(55, 0, 45, 10));

    // and they're measured in what they get
    const auto TEXT = CTextBuilder::begin()->text("Hello World Foo Bar Baz")->noEllipsize(true)->commence();
    FIRST->addChild(TEXT);

    const auto NATURAL = TEXT->preferredSize({0, 0}).value();
    const auto PARENT  = Hyprutils::Math::Vector2D{(NATURAL.x + 1) * 2, NATURAL.y * 10};
    EXPECT_GT(SP<IElement>{row}->preferredSize(PARENT, false)->y, NATURAL.y);
}

TEST(Element, percentChildrenAreMeasuredInWholePixels) {
    Tests::Tricks::createBackendSupport();

    // a few, as whether one wraps in the part of a pixel that's cut off depends on its exact width.
    // Glyphs are whole pixels wide, so it's at fractional scales that the part can be enough
    for (const auto& string : {"3.4 GiB / 16.0 GiB", "Hello World Foo Bar Baz", "Kernel, reclaimable", "1 234 RPM"}) {
        for (const auto& scale : {1.25F, 1.5F}) {
            const auto TEXT         = CTextBuilder::begin()->text(string)->noEllipsize(true)->commence();
            TEXT->m_impl->lastScale = scale;
            TEXT->m_impl->setPangoFont();

            const auto NATURAL = TEXT->preferredSize({0, 0}).value();

            const auto row  = CRowLayoutBuilder::begin()->commence();
            const auto CELL = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {0.25, 1.0}})->commence();
            CELL->addChild(TEXT);
            row->addChild(CELL);

            // around where it starts to wrap, with cells a part of a pixel wider than what they get
            for (double width = (NATURAL.x - 3) * 4; width < (NATURAL.x + 3) * 4; width += 1) {
                const auto MEASURED = SP<IElement>{row}->preferredSize({width, 1000.0}, false).value();
                g_positioner->position(row, {0.0, 0.0, width, MEASURED.y});

                const auto NEEDED = TEXT->preferredSize({CELL->impl->position.w, 1000.0})->y;
                EXPECT_GE(MEASURED.y, NEEDED) << string << ", scale " << scale << ", width " << width;
            }
        }
    }
}

// next to something fixed, what grows has what's left. It's measured in that too, like it's placed
TEST(Element, growingChildrenAreMeasuredInWhatsLeft) {
    Tests::Tricks::createBackendSupport();

    constexpr double FIXED = 10;
    constexpr size_t GAP   = 10;

    const auto       row    = CRowLayoutBuilder::begin()->gap(GAP)->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    const auto       column = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    const auto       text   = CTextBuilder::begin()->text("Hello World Foo Bar Baz Qux")->noEllipsize(true)->commence();
    column->setGrow(true, false);
    column->addChild(text);
    row->addChild(CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {FIXED, FIXED}})->commence());
    row->addChild(column);

    // the row would fit the text, but not next to the fixed one
    const auto NATURAL  = SP<IElement>{text}->preferredSize({0, 0}).value();
    const auto WIDTH    = NATURAL.x + GAP + FIXED / 2;
    const auto MEASURED = SP<IElement>{row}->measure(Hyprutils::Math::Vector2D{WIDTH, 0.0});
    EXPECT_GT(MEASURED.y, std::max(FIXED, NATURAL.y * 1.5));
    EXPECT_LE(MEASURED.x, WIDTH);

    // placed, it's as tall as it said
    g_positioner->position(row, Hyprutils::Math::CBox{0.0, 0.0, WIDTH, MEASURED.y});
    EXPECT_LE(text->impl->position.h, MEASURED.y);
    EXPECT_GT(text->impl->position.h, NATURAL.y * 1.5);
}

// e.g. a line on each side of a label, it's in the middle
TEST(Element, growingChildrenShareWhatsLeft) {
    Tests::Tricks::createBackendSupport();

    const auto row   = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 10}})->commence();
    const auto left  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 1}})->commence();
    const auto label = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {20, 10}})->commence();
    const auto right = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 1}})->commence();
    left->setGrow(true, false);
    right->setGrow(true, false);
    row->addChild(left);
    row->addChild(label);
    row->addChild(right);

    g_positioner->position(row, Hyprutils::Math::CBox{0.0, 0.0, 101.0, 10.0});

    // what doesn't divide goes to the first
    EXPECT_EQ(left->impl->position.w, 41);
    EXPECT_EQ(right->impl->position.w, 40);
    EXPECT_EQ(label->impl->position.x, 41);
}
