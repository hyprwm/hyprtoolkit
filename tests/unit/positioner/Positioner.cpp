#include <gtest/gtest.h>

#include <layout/Positioner.hpp>
#include <element/Element.hpp>
#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/ColumnLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include <cmath>
#include <optional>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(Positioner, main) {
    auto root = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {1000, 1000}})->commence();
    root->setMargin(4);
    auto rowLayoutMain = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(10)->commence();
    root->addChild(rowLayoutMain);

    auto columnLayoutLeft = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(10)->commence();
    auto childLeft        = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 200}})->commence();

    auto nullRight = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    nullRight->setGrow(true);

    auto columnLayoutRight = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->gap(10)->commence();
    auto childRight        = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {200, 300}})->commence();
    auto childRight2       = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {200, 300}})->commence();

    childRight->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    childRight2->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    columnLayoutRight->setPositionMode(IElement::HT_POSITION_ABSOLUTE);

    nullRight->addChild(columnLayoutRight);
    rowLayoutMain->addChild(columnLayoutLeft);
    rowLayoutMain->addChild(nullRight);

    columnLayoutLeft->addChild(childLeft);

    columnLayoutRight->addChild(childRight);
    columnLayoutRight->addChild(childRight2);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(root->impl->position, CBox(4, 4, 992, 992));
    EXPECT_EQ(rowLayoutMain->impl->position, CBox(4, 4, 992, 992));
    EXPECT_EQ(columnLayoutLeft->impl->position, CBox(4, 4, 100, 992));
    EXPECT_EQ(columnLayoutRight->impl->position, CBox(114, 4, 200, 610));
    EXPECT_EQ(childRight2->impl->position, CBox(114, 314, 200, 300));
}

TEST(Positioner, measure) {
    Tests::Tricks::createBackendSupport();

    const auto text   = CTextBuilder::begin()->text("Hello World Foo Bar Baz")->noEllipsize(true)->commence();
    const auto box    = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 20}})->commence();
    const auto inner  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    const auto column = CColumnLayoutBuilder::begin()->gap(5)->commence();
    column->setMargin(3);
    inner->addChild(text);
    column->addChild(inner);
    column->addChild(box);

    const auto TEXT = text->measure();
    EXPECT_GT(TEXT.x, 0);
    EXPECT_GT(TEXT.y, 0);
    EXPECT_EQ(column->measure(), TEXT + Vector2D(6, 20 + 5 + 6));

    // wraps
    const auto NARROW = column->measure({std::floor(TEXT.x / 2), 0.0});
    EXPECT_LE(NARROW.x, std::floor(TEXT.x / 2));
    EXPECT_GT(NARROW.y, column->measure().y);

    // nothing was laid out for it
    EXPECT_FALSE(column->impl->positionerData);
    EXPECT_EQ(text->impl->position, CBox{});
}

TEST(Positioner, layoutAlign) {
    const auto BOX    = [] { return CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 20}})->commence(); };
    const auto row    = CRowLayoutBuilder::begin()->commence();
    const auto column = CColumnLayoutBuilder::begin()->commence();
    const auto inRow = BOX(), inColumn = BOX();
    row->addChild(inRow);
    column->addChild(inColumn);

    const auto place = [&](std::optional<eLayoutAlign> align) {
        if (align) {
            row->rebuild()->align(*align)->commence();
            column->rebuild()->align(*align)->commence();
        }

        g_positioner->position(row, {5, 5, 100, 100});
        g_positioner->position(column, {5, 5, 100, 100});
    };

    place(std::nullopt);
    EXPECT_EQ(inRow->impl->position, CBox(5, 45, 10, 20));
    EXPECT_EQ(inColumn->impl->position, CBox(50, 5, 10, 20));

    place(HT_LAYOUT_ALIGN_START);
    EXPECT_EQ(inRow->impl->position, CBox(5, 5, 10, 20));
    EXPECT_EQ(inColumn->impl->position, CBox(5, 5, 10, 20));

    place(HT_LAYOUT_ALIGN_END);
    EXPECT_EQ(inRow->impl->position, CBox(5, 85, 10, 20));
    EXPECT_EQ(inColumn->impl->position, CBox(95, 5, 10, 20));

    place(HT_LAYOUT_ALIGN_STRETCH);
    EXPECT_EQ(inRow->impl->position, CBox(5, 5, 10, 100));
    EXPECT_EQ(inColumn->impl->position, CBox(5, 5, 100, 20));
}

TEST(Positioner, layoutJustify) {
    const auto row = CRowLayoutBuilder::begin()->gap(5)->commence();

    for (size_t i = 0; i < 3; ++i) {
        row->addChild(CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence());
    }

    const auto place = [&row](eLayoutJustify justify) {
        row->rebuild()->justify(justify)->commence();
        g_positioner->position(row, {0, 0, 100, 10});

        std::vector<double> positions;
        for (const auto& child : row->impl->children) {
            positions.emplace_back(child->impl->position.x);
        }
        return positions;
    };

    using Positions = std::vector<double>;

    EXPECT_EQ(place(HT_LAYOUT_JUSTIFY_START), (Positions{0, 15, 30}));
    EXPECT_EQ(place(HT_LAYOUT_JUSTIFY_CENTER), (Positions{30, 45, 60}));
    EXPECT_EQ(place(HT_LAYOUT_JUSTIFY_END), (Positions{60, 75, 90}));
    EXPECT_EQ(place(HT_LAYOUT_JUSTIFY_SPACE_BETWEEN), (Positions{0, 45, 90}));

    // nothing left to spread
    row->impl->children.front()->setGrow(true);
    EXPECT_EQ(place(HT_LAYOUT_JUSTIFY_END), (Positions{0, 75, 90}));
    row->impl->children.front()->setGrow(false);

    // only the first one fits, the others don't take any space
    row->rebuild()->justify(HT_LAYOUT_JUSTIFY_END)->commence();
    g_positioner->position(row, {0, 0, 20, 10});
    EXPECT_EQ(row->impl->children.front()->impl->position.x, 10);

    // a hidden child doesn't count
    row->impl->children.at(1)->setVisible(false);
    EXPECT_EQ(place(HT_LAYOUT_JUSTIFY_SPACE_BETWEEN).back(), 90);
}

TEST(Positioner, align) {
    auto root  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {1000, 1000}})->commence();
    auto child = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {10, 10}})->commence();
    child->setPositionMode(IElement::HT_POSITION_ABSOLUTE);

    root->addChild(child);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(0, 0, 10, 10));

    child->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, true);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(0, 495, 10, 10));

    child->setPositionFlag(IElement::HT_POSITION_FLAG_HCENTER, true);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(495, 495, 10, 10));

    child->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, false);
    child->setPositionFlag(IElement::HT_POSITION_FLAG_TOP, true);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(495, 0, 10, 10));

    child->setPositionFlag(IElement::HT_POSITION_FLAG_TOP, false);
    child->setPositionFlag(IElement::HT_POSITION_FLAG_BOTTOM, true);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(495, 990, 10, 10));

    child->setPositionFlag(IElement::HT_POSITION_FLAG_HCENTER, false);
    child->setPositionFlag(IElement::HT_POSITION_FLAG_RIGHT, true);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(990, 990, 10, 10));

    child->setPositionFlag(IElement::HT_POSITION_FLAG_RIGHT, false);
    child->setPositionFlag(IElement::HT_POSITION_FLAG_LEFT, true);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(child->impl->position, CBox(0, 990, 10, 10));
}

// fixed-size sibling + setGrow sibling should split parent height: fixed gets its size, grow gets the rest
TEST(Positioner, columnLayoutGrowFillsRemaining) {
    auto root = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {1000, 1000}})->commence();

    auto col = CColumnLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(0)->commence();
    root->addChild(col);

    auto fixed = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {1000, 30}})->commence();
    auto grow  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();
    grow->setGrow(true);

    col->addChild(fixed);
    col->addChild(grow);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(fixed->impl->position.h, 30);
    EXPECT_EQ(grow->impl->position.h, 970);
    EXPECT_EQ(grow->impl->position.y, 30);
}

TEST(Positioner, rowLayoutGrowFillsRemaining) {
    auto root = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {1000, 1000}})->commence();

    auto row = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(0)->commence();
    root->addChild(row);

    auto fixed = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {30, 1000}})->commence();
    auto grow  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    grow->setGrow(true);

    row->addChild(fixed);
    row->addChild(grow);

    g_positioner->position(root, {{}, {1000, 1000}});
    g_positioner->positionChildren(root);

    EXPECT_EQ(fixed->impl->position.w, 30);
    EXPECT_EQ(grow->impl->position.w, 970);
    EXPECT_EQ(grow->impl->position.x, 30);
}

// overflow path: a child that doesn't fit must not size_t-underflow when
// shrinking earlier siblings. before the fix, sizes[j] -= needs - sizes[j]
// could wrap to ~2^64 and the layout would explode.
TEST(Positioner, rowLayoutOverflowShrinkDoesNotUnderflow) {
    auto root = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {200, 100}})->commence();

    auto row = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(0)->commence();
    root->addChild(row);

    // three 100-px children, parent only has 200, last one cannot fit
    auto a = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 100}})->commence();
    auto b = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 100}})->commence();
    auto c = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {100, 100}})->commence();

    row->addChild(a);
    row->addChild(b);
    row->addChild(c);

    g_positioner->position(root, {{}, {200, 100}});
    g_positioner->positionChildren(root);

    // every realised width must be sane (<= parent width). underflow would
    // produce nonsense in the gigabytes.
    EXPECT_LE(a->impl->position.w, 200);
    EXPECT_LE(b->impl->position.w, 200);
    EXPECT_LE(c->impl->position.w, 200);
}

// a child that didn't fit has to come back once there's room to squeeze it in, even if
// that's less than it would like to have.
TEST(Positioner, rowLayoutSqueezedChildRecovers) {
    Tests::Tricks::createBackendSupport();

    const auto row    = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(0)->commence();
    const auto fixed  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {50, 50}})->commence();
    const auto button = CButtonBuilder::begin()->label("Button")->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 50}})->commence();
    row->addChild(fixed);
    row->addChild(button);

    g_positioner->position(row, {{}, {55, 50}});
    EXPECT_TRUE(button->impl->failedPositioning);

    g_positioner->position(row, {{}, {500, 50}});
    EXPECT_FALSE(button->impl->failedPositioning);
    EXPECT_EQ(button->impl->position.x, 50);
    EXPECT_EQ(button->impl->position.w, 450);
}

// the fit check tolerates one pixel, so there can be less than nothing left to squeeze into.
TEST(Positioner, rowLayoutSqueezeDoesNotUnderflow) {
    Tests::Tricks::createBackendSupport();

    const auto row    = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->gap(0)->commence();
    const auto fixed  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {101, 50}})->commence();
    const auto filler = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    row->addChild(fixed);
    row->addChild(filler);

    g_positioner->position(row, {{}, {100, 50}});
    EXPECT_EQ(fixed->impl->position.w, 101);
    EXPECT_EQ(filler->impl->position.w, 0);
}
