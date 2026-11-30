#include <gtest/gtest.h>

#include <hyprtoolkit/element/Rectangle.hpp>

#include <element/Element.hpp>
#include <layout/Positioner.hpp>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(Element, rectangleOpaqueBoxAvoidsTheLargestCorner) {
    Tests::Tricks::createBackendSupport();

    const SP<IElement> ELEMENT = CRectangleBuilder::begin()->rounding({.topRight = 4, .bottomLeft = 12})->borderThickness(2)->commence();
    g_positioner->position(ELEMENT, {10, 20, 100, 80});

    EXPECT_EQ(ELEMENT->opaqueBox(), CBox(14, 14, 72, 52));
}
