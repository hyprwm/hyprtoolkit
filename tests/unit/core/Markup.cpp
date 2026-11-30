#include <gtest/gtest.h>

#include <hyprtoolkit/core/Markup.hpp>
#include <element/text/Text.hpp>

#include "../tricks/Tricks.hpp"

using namespace Hyprtoolkit;

TEST(Markup, escapedTextIsShownAsIs) {
    Tests::Tricks::createBackendSupport();

    const std::string NASTY = R"(<b>"it's"</b> &amp; <a href="https://hypr.land">this</a> > <)";
    const auto        text  = CTextBuilder::begin()->text(Markup::escape(NASTY))->commence();

    EXPECT_STREQ(pango_layout_get_text(text->m_impl->pangoData.layout), NASTY.c_str());
    EXPECT_TRUE(text->m_impl->parsedLinks.empty());
}

TEST(Markup, plainTextIsLeftAlone) {
    EXPECT_EQ(Markup::escape("zażółć 🧑‍🌾"), "zażółć 🧑‍🌾");
    EXPECT_EQ(Markup::escape(""), "");
}
