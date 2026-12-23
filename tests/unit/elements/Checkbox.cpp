#include <gtest/gtest.h>

#include <element/checkbox/Checkbox.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <hyprtoolkit/element/RadioGroup.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <layout/Positioner.hpp>

#include "../tricks/Tricks.hpp"
#include "element/Element.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(Element, checkboxRebuildAppliesStyle) {
    Tests::Tricks::createBackendSupport();

    const auto checkbox   = CCheckboxBuilder::begin()->toggled(true)->commence();
    const auto background = checkbox->impl->children.at(0);
    ASSERT_EQ(background->impl->children.size(), 1);
    EXPECT_NE(dynamic_cast<CCheckmarkElement*>(background->impl->children.at(0).get()), nullptr);

    checkbox->rebuild()->style(HT_CHECKBOX_STYLE_RADIO)->commence();

    ASSERT_EQ(background->impl->children.size(), 1);
    EXPECT_NE(dynamic_cast<CRectangleElement*>(background->impl->children.at(0).get()), nullptr);
    EXPECT_TRUE(checkbox->state());

    checkbox->rebuild()->style(HT_CHECKBOX_STYLE_CHECKMARK)->commence();

    ASSERT_EQ(background->impl->children.size(), 1);
    EXPECT_NE(dynamic_cast<CCheckmarkElement*>(background->impl->children.at(0).get()), nullptr);
}

TEST(Element, radioGroupSurvivesCallbackRebuild) {
    Tests::Tricks::createBackendSupport();

    const auto first  = CCheckboxBuilder::begin()->style(HT_CHECKBOX_STYLE_RADIO)->toggled(true)->commence();
    const auto second = CCheckboxBuilder::begin()->style(HT_CHECKBOX_STYLE_RADIO)->commence();
    const auto group  = CRadioGroup::create();
    group->add(first);
    group->add(second);

    int toggles = 0, selections = 0;
    second->rebuild()->onToggled([&toggles](SP<CCheckboxElement>, bool) { ++toggles; })->commence();
    group->onSelected([&selections](SP<CCheckboxElement>) { ++selections; });

    second->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, true);
    second->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, false);

    EXPECT_EQ(toggles, 1);
    EXPECT_EQ(selections, 1);
    EXPECT_FALSE(first->state());
    EXPECT_TRUE(second->state());
    EXPECT_EQ(group->selected(), second);
}

TEST(Element, checkboxLabelExtendsHitbox) {
    Tests::Tricks::createBackendSupport();

    // a link would make a regular text take the mouse
    const auto checkbox = CCheckboxBuilder::begin()->label("Accept the <a href=\"https://hypr.land\">terms</a>")->commence();
    const auto root     = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {500, 100}})->commence();
    root->addChild(checkbox);
    g_positioner->position(root, {{}, {500, 100}});

    const auto layout = checkbox->impl->children.at(0);
    ASSERT_EQ(layout->impl->children.size(), 2);
    const auto box   = layout->impl->children.at(0);
    const auto label = layout->impl->children.at(1);

    EXPECT_EQ(box->impl->position.size(), Vector2D(14, 14));
    EXPECT_GT(label->impl->position.w, 0);
    EXPECT_GT(label->impl->position.x, box->impl->position.x + box->impl->position.w);

    EXPECT_TRUE(checkbox->impl->position.containsPoint(box->impl->position.middle()));
    EXPECT_TRUE(checkbox->impl->position.containsPoint(label->impl->position.middle()));
    EXPECT_TRUE(SP<IElement>{checkbox}->acceptsMouseInput());
    EXPECT_FALSE(label->acceptsMouseInput());

    checkbox->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, true);
    checkbox->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, false);
    EXPECT_TRUE(checkbox->state());
}

TEST(Element, checkboxRebuildAppliesLabel) {
    Tests::Tricks::createBackendSupport();

    const auto checkbox  = CCheckboxBuilder::begin()->toggled(true)->commence();
    const auto element   = SP<IElement>{checkbox};
    const auto box       = checkbox->impl->children.at(0);
    const auto unlabeled = element->preferredSize({500, 500});
    EXPECT_EQ(unlabeled, Vector2D(14, 14));

    checkbox->rebuild()->label("short")->commence();
    const auto shortLabel = element->preferredSize({500, 500});
    EXPECT_GT(shortLabel->x, unlabeled->x);

    checkbox->rebuild()->label("a much longer label")->style(HT_CHECKBOX_STYLE_RADIO)->commence();
    EXPECT_GT(element->preferredSize({500, 500})->x, shortLabel->x);
    EXPECT_EQ(checkbox->impl->children.size(), 1);

    checkbox->rebuild()->label("")->commence();
    EXPECT_EQ(element->preferredSize({500, 500}), unlabeled);
    ASSERT_EQ(checkbox->impl->children.size(), 1);
    EXPECT_EQ(checkbox->impl->children.at(0), box);
    EXPECT_EQ(box->impl->parent.lock(), element);
    EXPECT_TRUE(checkbox->state());
}

TEST(Element, checkboxLabelShrinksBeforeSiblings) {
    Tests::Tricks::createBackendSupport();

    const auto row      = CRowLayoutBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})->commence();
    const auto checkbox = CCheckboxBuilder::begin()->label("a label that can't possibly fit in here")->commence();
    const auto sibling  = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {60, 20}})->commence();
    row->addChild(checkbox);
    row->addChild(sibling);

    const auto box = checkbox->impl->children.at(0)->impl->children.at(0);

    for (const float WIDTH : {120.F, 82.F}) {
        g_positioner->position(row, {{}, {WIDTH, 40.F}});

        EXPECT_FALSE(sibling->impl->failedPositioning);
        EXPECT_EQ(sibling->impl->position.w, 60);
        EXPECT_FALSE(box->impl->failedPositioning);
        EXPECT_EQ(box->impl->position.size(), Vector2D(14, 14));
        EXPECT_LE(checkbox->impl->position.w, WIDTH - 60 + 1);
    }

    // too narrow for both, the box must not be squeezed out of its own checkbox
    g_positioner->position(row, {{}, {76.F, 40.F}});
    EXPECT_FALSE(box->impl->failedPositioning);
}

TEST(Element, checkboxSurvivesBeingDestroyedInCallback) {
    Tests::Tricks::createBackendSupport();

    int  toggles  = 0;
    auto checkbox = CCheckboxBuilder::begin()->commence();
    checkbox
        ->rebuild() //
        ->onToggled([&](SP<CCheckboxElement>, bool) {
            ++toggles;
            checkbox.reset();
        })
        ->commence();

    const WP<CCheckboxElement> WEAK = checkbox;

    checkbox->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, true);
    checkbox->impl->m_externalEvents.mouseButton.emit(Input::MOUSE_BUTTON_LEFT, false);

    EXPECT_EQ(toggles, 1);
    EXPECT_TRUE(WEAK.expired());
}

// its box is added in the constructor, it has to know its parent to hide with it
TEST(Element, checkboxHidesWithItsParent) {
    Tests::Tricks::createBackendSupport();

    const auto parent   = CNullBuilder::begin()->commence();
    const auto checkbox = CCheckboxBuilder::begin()->toggled(true)->commence();
    parent->addChild(checkbox);
    parent->setVisible(false);

    checkbox->impl->breadthfirst([](SP<IElement> e) { EXPECT_FALSE(e->impl->shown()); });
}
