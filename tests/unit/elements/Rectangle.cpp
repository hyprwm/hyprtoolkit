#include <gtest/gtest.h>

#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>

#include <element/Element.hpp>
#include <layout/Positioner.hpp>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(Element, refreshColorsReachesChildren) {
    Tests::Tricks::createBackendSupport();

    bool       opaque = false;
    const auto parent = CNullBuilder::begin()->commence();
    const auto rect   = CRectangleBuilder::begin()->color([&opaque] { return CHyprColor{1.F, 1.F, 1.F, opaque ? 1.F : 0.5F}; })->commence();
    rect->animateColor(SNoAnimation{});
    parent->addChild(rect);

    const SP<IElement> ELEMENT = rect;
    g_positioner->position(ELEMENT, {0, 0, 10, 10});
    EXPECT_TRUE(ELEMENT->opaqueBox().empty());

    opaque = true;
    EXPECT_TRUE(ELEMENT->opaqueBox().empty());

    parent->refreshColors();
    EXPECT_FALSE(ELEMENT->opaqueBox().empty());
}

TEST(Element, rectangleOpaqueBoxAvoidsTheLargestCorner) {
    Tests::Tricks::createBackendSupport();

    const SP<IElement> ELEMENT = CRectangleBuilder::begin()->rounding({.topRight = 4, .bottomLeft = 12})->borderThickness(2)->commence();
    g_positioner->position(ELEMENT, {10, 20, 100, 80});

    EXPECT_EQ(ELEMENT->opaqueBox(), CBox(14, 14, 72, 52));
}
