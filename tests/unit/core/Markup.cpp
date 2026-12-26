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

TEST(Markup, unescapeUndoesEscape) {
    const std::string NASTY = R"(<b>"it's"</b> &amp; > < &unknown; &)";
    EXPECT_EQ(Markup::unescape(Markup::escape(NASTY)), NASTY);
    EXPECT_EQ(Markup::unescape("a=1&amp;b=&#39;2&#39;"), "a=1&b='2'");
}

TEST(Markup, linksAreWhatTheyStandFor) {
    Tests::Tricks::createBackendSupport();

    const auto text = CTextBuilder::begin()->text(R"(<a href="https://x.org/?a=1&amp;b=2">x</a>)")->commence();

    ASSERT_EQ(text->m_impl->parsedLinks.size(), 1);
    EXPECT_EQ(text->m_impl->parsedLinks.front().link, "https://x.org/?a=1&b=2");
}

TEST(Markup, plainTextIsLeftAlone) {
    EXPECT_EQ(Markup::escape("zażółć 🧑‍🌾"), "zażółć 🧑‍🌾");
    EXPECT_EQ(Markup::escape(""), "");
}
