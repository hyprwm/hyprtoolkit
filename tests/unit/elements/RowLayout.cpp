#include <gtest/gtest.h>

#include <cmath>

#include <element/rowLayout/RowLayout.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include "../tricks/Tricks.hpp"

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
