#include <gtest/gtest.h>

#include <element/text/Text.hpp>
#include <hyprtoolkit/element/Button.hpp>
#include <hyprtoolkit/element/Checkbox.hpp>
#include <hyprtoolkit/element/Combobox.hpp>
#include <hyprtoolkit/element/Spinbox.hpp>

#include "../tricks/Tricks.hpp"
#include "element/Element.hpp"

using namespace Hyprtoolkit;

using Texts = std::vector<std::string>;

// what all the text in an element reads, as drawn
static Texts shownTexts(const SP<IElement>& element) {
    Texts texts;
    element->impl->breadthfirst([&texts](SP<IElement> e) {
        if (const auto TEXT = dynamicPointerCast<CTextElement>(e); TEXT)
            texts.emplace_back(pango_layout_get_text(TEXT->m_impl->pangoData.layout));
    });
    return texts;
}

TEST(Element, buttonMarkup) {
    Tests::Tricks::createBackendSupport();

    const auto button = CButtonBuilder::begin()->label("<b>a</b>")->markup(false)->commence();
    EXPECT_EQ(shownTexts(button), Texts{"<b>a</b>"});

    button->setLabel("<i>b</i>");
    EXPECT_EQ(shownTexts(button), Texts{"<i>b</i>"});

    button->rebuild()->markup(true)->commence();
    EXPECT_EQ(shownTexts(button), Texts{"b"});
}

TEST(Element, checkboxMarkup) {
    Tests::Tricks::createBackendSupport();

    const auto checkbox = CCheckboxBuilder::begin()->label("<b>a</b>")->markup(false)->commence();
    EXPECT_EQ(shownTexts(checkbox), Texts{"<b>a</b>"});

    checkbox->rebuild()->markup(true)->commence();
    EXPECT_EQ(shownTexts(checkbox), Texts{"a"});
}

TEST(Element, comboboxMarkup) {
    Tests::Tricks::createBackendSupport();

    const auto combobox = CComboboxBuilder::begin()->items({"<b>a</b>", "<i>b</i>"})->markup(false)->commence();
    EXPECT_EQ(shownTexts(combobox), Texts{"<b>a</b>"});

    combobox->setCurrent(1);
    EXPECT_EQ(shownTexts(combobox), Texts{"<i>b</i>"});

    combobox->rebuild()->markup(true)->commence();
    EXPECT_EQ(shownTexts(combobox), Texts{"b"});
}

TEST(Element, spinboxMarkup) {
    Tests::Tricks::createBackendSupport();

    const auto spinbox = CSpinboxBuilder::begin()->label("<u>pick</u>")->items({"<b>a</b>", "<i>b</i>"})->markup(false)->commence();
    EXPECT_EQ(shownTexts(spinbox), (Texts{"<u>pick</u>", "<b>a</b>"}));

    spinbox->setCurrent(1);
    EXPECT_EQ(shownTexts(spinbox), (Texts{"<u>pick</u>", "<i>b</i>"}));

    spinbox->rebuild()->markup(true)->commence();
    EXPECT_EQ(shownTexts(spinbox), (Texts{"pick", "b"}));
}
