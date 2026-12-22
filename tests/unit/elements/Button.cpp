#include <gtest/gtest.h>

#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/Image.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/Text.hpp>

#include "../tricks/Tricks.hpp"
#include "element/Element.hpp"
#include "system/Icons.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(Element, buttonRebuildAppliesLabelLayout) {
    Tests::Tricks::createBackendSupport();

    const auto button  = CButtonBuilder::begin()->fontSize({CFontSize::HT_FONT_ABSOLUTE, 12.F})->commence();
    const auto element = SP<IElement>{button};
    const auto before  = element->preferredSize({500, 500});

    button->rebuild()->fontSize({CFontSize::HT_FONT_ABSOLUTE, 24.F})->alignText(HT_FONT_ALIGN_RIGHT)->ellipsize(true)->commence();

    const auto after = element->preferredSize({500, 500});
    const auto label = button->impl->children.at(0)->impl->children.at(0);
    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(after.has_value());
    EXPECT_GT(after->y, before->y);
    EXPECT_TRUE(label->impl->positionFlags & IElement::HT_POSITION_FLAG_RIGHT);
    EXPECT_TRUE(label->impl->positionFlags & IElement::HT_POSITION_FLAG_VCENTER);
}

TEST(Element, buttonIsHiddenWithItsParent) {
    Tests::Tricks::createBackendSupport();

    const auto parent = CNullBuilder::begin()->commence();
    const auto button = CButtonBuilder::begin()->commence();
    parent->addChild(button);

    const auto label = button->impl->children.at(0)->impl->children.at(0);
    EXPECT_TRUE(label->impl->shown());

    parent->setVisible(false);
    EXPECT_FALSE(label->impl->shown());
}

TEST(Element, buttonShowsTheIconInsteadOfTheLabel) {
    Tests::Tricks::createBackendSupport();

    const auto missing = makeShared<CSystemIconDescription>();
    const auto found   = makeShared<CSystemIconDescription>();
    found->m_bestPath  = "/icons/document-open-recent-symbolic.svg";
    found->m_scalable  = true;

    const auto button     = CButtonBuilder::begin()->label("History")->icon(missing)->commence();
    const auto background = button->impl->children.at(0);
    const auto shows      = [&background]<typename T>() { return background->impl->children.size() == 1 && dynamicPointerCast<T>(background->impl->children.at(0)); };

    // the theme doesn't have it
    EXPECT_TRUE(shows.operator()<CTextElement>());

    button->rebuild()->icon(found)->commence();
    EXPECT_TRUE(shows.operator()<CImageElement>());

    button->rebuild()->icon(missing)->commence();
    EXPECT_TRUE(shows.operator()<CTextElement>());
}
