#include <gtest/gtest.h>

#include <element/text/Text.hpp>
#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/palette/Color.hpp>

#include <core/BackendContext.hpp>
#include <core/InternalBackend.hpp>
#include <layout/Positioner.hpp>
#include <renderer/RendererTexture.hpp>
#include <resource/assetCache/TextCache.hpp>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "../tricks/Tricks.hpp"
#include "element/Element.hpp"
#include "hyprtoolkit/element/Element.hpp"
#include "hyprtoolkit/element/Null.hpp"
#include "hyprtoolkit/element/Rectangle.hpp"
#include "hyprtoolkit/element/RowLayout.hpp"
#include "hyprtoolkit/types/FontTypes.hpp"
#include "hyprtoolkit/types/SizeType.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

TEST(Element, text) {
    Tests::Tricks::createBackendSupport();

    // pin the link color so the markup is deterministic regardless of the machine's theme
    g_palette->m_colors.linkText = CHyprColor(1.F, 0.F, 0.F, 1.F);

    auto text = CTextBuilder::begin()->text(R"(Hello <a href="https://hypr.land">link</a>! Hi <a href="https://hypr.land">link2</a>!)")->commence();

    EXPECT_EQ(text->m_impl->parsedText, "Hello <u><span foreground=\"#ff0000ff\">link</span></u>! Hi <u><span foreground=\"#ff0000ff\">link2</span></u>!");

    text.reset();
}

TEST(Element, textLinksAreWhereTheyAreShown) {
    Tests::Tricks::createBackendSupport();

    const auto text =
        CTextBuilder::begin()->text(R"(<b>é &amp; <i>so</i> <a href="https://hypr.land">one &lt;<i>link</i></a></b>, &#39;<a href="https://x.org">two</a>&#39;)")->commence();
    const auto SHOWN = std::string{pango_layout_get_text(text->m_impl->pangoData.layout)};
    const auto OF    = [&](const STextLink& link) { return SHOWN.substr(link.begin, link.end - link.begin); };

    ASSERT_EQ(text->m_impl->parsedLinks.size(), 2);
    EXPECT_EQ(OF(text->m_impl->parsedLinks[0]), "one <link");
    EXPECT_EQ(OF(text->m_impl->parsedLinks[1]), "two");
}

TEST(Element, textLinksAreFoundPastOddMarkup) {
    Tests::Tricks::createBackendSupport();

    const std::vector<std::pair<std::string, std::string>> CASES = {
        {R"(<span font_family="a>b">x</span> <a href="https://hypr.land">link</a> y)", "x link y"},
        {R"(<!-- a > b -->x <a href="https://hypr.land">link</a> y)", "x link y"},
        {R"(x <a href="https://hypr.land"><!-- don't -->link</a> y)", "x link y"},
        {R"(&#x4E2D; <a href="https://hypr.land">link</a>)", "中 link"},
    };

    for (const auto& [markup, shown] : CASES) {
        SCOPED_TRACE(markup);
        const auto text  = CTextBuilder::begin()->text(std::string{markup})->commence();
        const auto SHOWN = std::string{text->m_impl->shownText()};
        EXPECT_EQ(SHOWN, shown);

        ASSERT_EQ(text->m_impl->parsedLinks.size(), 1);
        const auto& LINK = text->m_impl->parsedLinks[0];
        EXPECT_EQ(SHOWN.substr(LINK.begin, LINK.end - LINK.begin), "link");
    }
}

TEST(Element, textLinksAreFoundInBrokenMarkup) {
    Tests::Tricks::createBackendSupport();

    // glib rejects the first one, only pango the second
    for (const std::string before : {"a & b ", "<nope>a</nope> "}) {
        SCOPED_TRACE(before);
        const auto text  = CTextBuilder::begin()->text(before + R"(<a href="https://hypr.land">one</a> <a href="https://x.org">two</a>)")->commence();
        const auto SHOWN = std::string{text->m_impl->shownText()};
        const auto OF    = [&](const STextLink& link) { return SHOWN.substr(link.begin, link.end - link.begin); };
        ASSERT_EQ(SHOWN, text->m_impl->parsedText);

        ASSERT_EQ(text->m_impl->parsedLinks.size(), 2);
        EXPECT_EQ(OF(text->m_impl->parsedLinks[0]), "one");
        EXPECT_EQ(OF(text->m_impl->parsedLinks[1]), "two");
    }
}

TEST(Element, textLinksAreHoveredOnEveryLine) {
    Tests::Tricks::createBackendSupport();

    const auto text    = CTextBuilder::begin()->text(R"(<b>before</b> <a href="https://hypr.land">a link that wraps</a> after)")->noEllipsize(true)->commence();
    const auto NATURAL = text->preferredSize({0, 0}).value();
    g_positioner->position(text, {0, 0, std::floor(NATURAL.x / 2), NATURAL.y * 4});
    text->m_impl->recheckTextBoxes();

    const auto& LINK  = text->m_impl->parsedLinks.at(0);
    const auto  BOXES = text->m_impl->getRangeBoxes(LINK.begin, LINK.end);
    ASSERT_GE(BOXES.size(), 2);
    EXPECT_GT(BOXES[1].y, BOXES[0].y);

    const auto HOVERS = [&](const Vector2D& pos) {
        text->impl->m_externalEvents.mouseMove.emit(pos);
        return text->m_impl->hoveredTextLink != nullptr;
    };

    for (const auto& box : BOXES) {
        EXPECT_TRUE(HOVERS(box.middle()));
    }

    EXPECT_FALSE(HOVERS(text->m_impl->getCharBox(0).middle()));
    EXPECT_FALSE(HOVERS(text->m_impl->getCharBox(LINK.end + 2).middle()));
}

class CRecordingClipboard final : public IClipboard {
  public:
    void setText(const std::string& text) override {
        m_text = text;
    }

    std::string getText() override {
        return m_text;
    }

    std::string m_text;
};

class CSelectableTextTest : public testing::Test {
  protected:
    void SetUp() override {
        Tests::Tricks::createBackendSupport();
        g_backendServices            = makeUnique<SBackendServices>(makeDefaultBackendServices());
        g_backendServices->clipboard = m_clipboard;
    }

    void TearDown() override {
        g_backendServices.reset();
    }

    void show(std::string&& markup) {
        m_text = CTextBuilder::begin()->text(std::move(markup))->selectable(true)->commence();

        const auto SIZE = m_text->preferredSize({0, 0}).value();
        g_positioner->position(m_text, {0, 0, SIZE.x, SIZE.y});
        m_text->m_impl->recheckTextBoxes();
    }

    // the left edge of a character
    Vector2D at(size_t offset) {
        const auto BOX = m_text->m_impl->getCharBox(offset);
        return {BOX.x + 1, BOX.y + (BOX.h / 2)};
    }

    void button(const Vector2D& pos, bool down, uint32_t clicks = 1) {
        m_text->impl->m_externalEvents.mouseButton2.emit({.button = Input::MOUSE_BUTTON_LEFT, .down = down, .local = pos, .clickCount = clicks});
    }

    void drag(const Vector2D& from, const Vector2D& to) {
        button(from, true);
        m_text->impl->m_externalEvents.mouseMove.emit(to);
        button(to, false);
    }

    std::string copied() {
        m_clipboard->m_text = "";
        m_text->impl->m_externalEvents.key.emit({.xkbKeysym = XKB_KEY_c, .modMask = Input::HT_MODIFIER_CTRL});
        return m_clipboard->m_text;
    }

    SP<CRecordingClipboard> m_clipboard = makeShared<CRecordingClipboard>();
    SP<CTextElement>        m_text;
};

TEST_F(CSelectableTextTest, copiesWhatWasDraggedOver) {
    show("one <b>é &amp; two</b> three");
    EXPECT_TRUE(m_text->acceptsMouseInput());
    EXPECT_TRUE(m_text->acceptsKeyboardInput());
    EXPECT_EQ(m_text->pointerShapeFn()(), HT_POINTER_TEXT);

    const std::string SHOWN = "one é & two three";
    const auto        FROM = SHOWN.find("é"), TO = SHOWN.find(" three");

    drag(at(FROM), at(TO));
    EXPECT_EQ(copied(), "é & two");

    // and the other way around
    drag(at(TO), at(FROM));
    EXPECT_EQ(copied(), "é & two");

    // it's over once the mouse is let go
    m_text->impl->m_externalEvents.mouseMove.emit(at(0));
    EXPECT_EQ(copied(), "é & two");
}

TEST_F(CSelectableTextTest, clicksSelectWordsAndEverything) {
    show("it isn't <i>über</i> nice");
    const std::string SHOWN = "it isn't über nice";

    button(at(SHOWN.find("n't")), true, 2);
    EXPECT_EQ(copied(), "isn't");

    button(at(SHOWN.find("ber")), true, 2);
    EXPECT_EQ(copied(), "über");

    button(at(0), true, 3);
    EXPECT_EQ(copied(), SHOWN);

    button(at(0), true);
    EXPECT_EQ(copied(), "");
}

TEST_F(CSelectableTextTest, losesTheSelectionWithTheFocusOrText) {
    show("hello");
    button(at(0), true, 3);
    m_text->impl->m_externalEvents.keyboardLeave.emit();
    EXPECT_FALSE(m_text->m_impl->hasSelection());

    button(at(0), true, 3);
    m_text->setText("hi");
    EXPECT_FALSE(m_text->m_impl->hasSelection());
}

TEST_F(CSelectableTextTest, linksCanBeSelected) {
    show(R"(see <a href="https://hypr.land">a link</a>)");

    m_text->impl->m_externalEvents.mouseMove.emit(at(6));
    EXPECT_EQ(m_text->pointerShapeFn()(), HT_POINTER_POINTER);

    // a shaky click isn't a selection
    button(at(6), true);
    m_text->impl->m_externalEvents.mouseMove.emit(at(6) + Vector2D{2, 0});
    EXPECT_FALSE(m_text->m_impl->hasSelection());

    m_text->impl->m_externalEvents.mouseMove.emit(at(10));
    EXPECT_EQ(m_text->pointerShapeFn()(), HT_POINTER_TEXT);
    button(at(10), false);
    EXPECT_EQ(copied(), "link");
}

TEST(Element, textIsntSelectableByDefault) {
    Tests::Tricks::createBackendSupport();

    const auto text = CTextBuilder::begin()->text("hello")->commence();
    EXPECT_FALSE(text->acceptsMouseInput());
    EXPECT_FALSE(text->acceptsKeyboardInput());

    text->impl->m_externalEvents.mouseButton2.emit({.button = Input::MOUSE_BUTTON_LEFT, .clickCount = 3});
    EXPECT_FALSE(text->m_impl->hasSelection());
}

class CDummyTexture final : public IRendererTexture {
  public:
    size_t id() override {
        return 0;
    }

    eTextureType type() override {
        return TEXTURE_GL;
    }

    void destroy() override {
        ;
    }

    eImageFitMode fitMode() override {
        return IMAGE_FIT_MODE_STRETCH;
    }

    Vector2D size() override {
        return {10, 5};
    }
};

static Asset::STextCacheKey cacheKeyOf(const SP<CTextElement>& text) {
    return text->m_impl->cacheKey(text->m_impl->resourceData());
}

TEST(Element, textCacheKeyCoversTheLook) {
    Tests::Tricks::createBackendSupport();

    const auto a = CTextBuilder::begin()->text("Hello")->commence();
    const auto b = CTextBuilder::begin()->text("Hello")->commence();
    EXPECT_EQ(cacheKeyOf(a), cacheKeyOf(b));
    EXPECT_EQ(cacheKeyOf(a).hash(), cacheKeyOf(b).hash());

    b->rebuild()->fontSize(CFontSize{CFontSize::HT_FONT_H1})->commence();
    EXPECT_NE(cacheKeyOf(a), cacheKeyOf(b));

    b->rebuild()->fontSize(CFontSize{CFontSize::HT_FONT_TEXT})->color([] { return CHyprColor{1.F, 0.F, 0.F, 1.F}; })->commence();
    EXPECT_NE(cacheKeyOf(a), cacheKeyOf(b));

    // animated colors are tinted at paint, so all of them share one white texture
    a->animateColor(SBezierAnimation{});
    b->animateColor(SBezierAnimation{});
    EXPECT_EQ(cacheKeyOf(a), cacheKeyOf(b));
}

TEST(Element, textCacheKeyOnlyKeysBoxesTheTextDoesntFit) {
    Tests::Tricks::createBackendSupport();

    const auto a       = CTextBuilder::begin()->text("Hello World")->commence();
    const auto b       = CTextBuilder::begin()->text("Hello World")->commence();
    const auto NATURAL = a->preferredSize({0, 0}).value();

    g_positioner->position(a, {0, 0, NATURAL.x + 50, NATURAL.y});
    g_positioner->position(b, {0, 0, NATURAL.x + 80, NATURAL.y * 2});
    EXPECT_EQ(cacheKeyOf(a), cacheKeyOf(b));

    // ellipsized, which looks different
    g_positioner->position(b, {0, 0, std::floor(NATURAL.x / 2), NATURAL.y});
    EXPECT_NE(cacheKeyOf(a), cacheKeyOf(b));
}

TEST(Element, textWaitsOnAnIdenticalRender) {
    Tests::Tricks::createBackendSupport();
    g_backendServices = makeUnique<SBackendServices>(makeDefaultBackendServices());

    const auto text  = CTextBuilder::begin()->text("Shared")->async(true)->commence();
    const auto entry = makeShared<Asset::CAssetCacheEntry>("text");
    Asset::textCache()->cache(cacheKeyOf(text), entry);

    text->m_impl->renderTex();
    EXPECT_EQ(text->m_impl->pendingEntry, entry);
    EXPECT_FALSE(text->m_impl->tex);

    const SP<IRendererTexture> TEX = makeShared<CDummyTexture>();
    entry->texDone(TEX);
    EXPECT_EQ(text->m_impl->tex, TEX);
    EXPECT_EQ(text->m_impl->size, Vector2D(10, 5));
    EXPECT_FALSE(text->m_impl->pendingEntry);

    g_backendServices.reset();
}

TEST(Element, textWithoutMarkupIsShownAsIs) {
    Tests::Tricks::createBackendSupport();

    const std::string TEXT  = R"(<b>bold</b> & <a href="https://hypr.land">link</a>)";
    const auto        text  = CTextBuilder::begin()->text(std::string{TEXT})->markup(false)->commence();
    const auto        SHOWN = [&text] { return std::string{pango_layout_get_text(text->m_impl->pangoData.layout)}; };

    EXPECT_EQ(SHOWN(), TEXT);
    EXPECT_FALSE(text->acceptsMouseInput());

    text->setText("<i>other</i>");
    EXPECT_EQ(SHOWN(), "<i>other</i>");

    text->m_impl->needsTexRefresh = false;
    text->rebuild()->markup(true)->commence();
    EXPECT_EQ(SHOWN(), "other");
    EXPECT_TRUE(text->m_impl->needsTexRefresh);
}

TEST(Element, synchronousTextRebuildSchedulesTextureRefresh) {
    Tests::Tricks::createBackendSupport();

    const auto text = CTextBuilder::begin()->text("Before")->async(false)->commence();
    EXPECT_FALSE(text->m_impl->needsTexRefresh);

    text->rebuild()->text("After")->commence();
    EXPECT_TRUE(text->m_impl->needsTexRefresh);
}

TEST(Element, textClampRebuildSchedulesTextureRefresh) {
    Tests::Tricks::createBackendSupport();

    const auto text = CTextBuilder::begin()->text("Text")->commence();
    EXPECT_FALSE(text->m_impl->needsTexRefresh);

    text->rebuild()->clampSize({100, 20})->commence();
    EXPECT_TRUE(text->m_impl->needsTexRefresh);
}

TEST(Element, textRepositionOnlyRefreshesWhenTheBoxMatters) {
    Tests::Tricks::createBackendSupport();

    const auto text    = CTextBuilder::begin()->text("Hello World")->commence();
    const auto NATURAL = text->preferredSize({0, 0}).value();

    const auto place = [&text](const CBox& box) {
        text->m_impl->needsTexRefresh = false;
        g_positioner->position(text, box);
        return text->m_impl->needsTexRefresh;
    };

    EXPECT_TRUE(place({0, 0, NATURAL.x + 50, NATURAL.y}));
    EXPECT_FALSE(place({30, 20, NATURAL.x + 50, NATURAL.y}));           // moved
    EXPECT_FALSE(place({30, 20, NATURAL.x + 80, NATURAL.y}));           // wider, still fits
    EXPECT_FALSE(place({30, 20, NATURAL.x + 80, NATURAL.y * 2}));       // taller, still one line
    EXPECT_TRUE(place({30, 20, std::floor(NATURAL.x / 2), NATURAL.y})); // has to be ellipsized
    EXPECT_TRUE(place({30, 20, NATURAL.x + 80, NATURAL.y}));            // and back to the full text
}

TEST(Element, textPreferredSize) {
    Tests::Tricks::createBackendSupport();

    auto       text = CTextBuilder::begin()->text("Hello World Foo Bar Baz")->noEllipsize(true)->commence();

    const auto NATURAL_SIZE = text->preferredSize({0, 0});
    EXPECT_TRUE(NATURAL_SIZE.has_value());

    const auto CLAMPED_WIDTH = std::floor(NATURAL_SIZE->x * 3 / 4);

    const auto WRAPPED_SIZE = text->preferredSize({CLAMPED_WIDTH, NATURAL_SIZE->y * 3});
    EXPECT_TRUE(WRAPPED_SIZE.has_value());
    EXPECT_LE(WRAPPED_SIZE->x, CLAMPED_WIDTH);
    EXPECT_GT(WRAPPED_SIZE->y, NATURAL_SIZE->y);

    text->rebuild()->noEllipsize(false)->commence();
    const auto ELLIPSIZED_SIZE = text->preferredSize({CLAMPED_WIDTH, NATURAL_SIZE->y * 3});
    EXPECT_TRUE(ELLIPSIZED_SIZE.has_value());
    EXPECT_LE(ELLIPSIZED_SIZE->x, CLAMPED_WIDTH);
    EXPECT_EQ(ELLIPSIZED_SIZE->y, NATURAL_SIZE->y);

    const auto FINAL_NATURAL_SIZE = text->preferredSize({0, 0});
    EXPECT_TRUE(FINAL_NATURAL_SIZE.has_value());
    EXPECT_EQ(FINAL_NATURAL_SIZE->x, NATURAL_SIZE->x);
    EXPECT_EQ(FINAL_NATURAL_SIZE->y, NATURAL_SIZE->y);

    text.reset();
}

TEST(Element, textPreferredSizeIgnoresTheAlignment) {
    Tests::Tricks::createBackendSupport();

    for (const auto& align : {HT_FONT_ALIGN_LEFT, HT_FONT_ALIGN_CENTER, HT_FONT_ALIGN_RIGHT}) {
        for (const auto& scale : {1.F, 1.25F, 1.5F}) {
            auto text               = CTextBuilder::begin()->text("Hello World")->align(align)->noEllipsize(true)->commence();
            text->m_impl->lastScale = scale;
            text->m_impl->setPangoFont();

            const auto NATURAL_SIZE = text->preferredSize({0, 0});
            ASSERT_TRUE(NATURAL_SIZE.has_value());

            // where it's aligned to can be in the middle of a pixel
            for (double extra = 0; extra < 20; ++extra) {
                EXPECT_EQ(text->preferredSize(*NATURAL_SIZE + Vector2D{extra, 0.0}), NATURAL_SIZE) << "align " << (int)align << ", scale " << scale << ", extra " << extra;
            }
        }
    }
}

TEST(Element, textGrowsAgainstNeighbor) {
    Tests::Tricks::createBackendSupport();

    const CBox POSITION = {0, 0, 1000, 100};

    auto       layout = CRowLayoutBuilder::begin()->commence();
    auto       text   = CTextBuilder::begin()->text("Hello World Foo Bar Baz")->commence();
    auto       rect   = CRectangleBuilder::begin()->size({CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 10}})->commence();
    rect->setGrow(true);

    layout->addChild(text);
    layout->addChild(rect);

    g_positioner->position(layout, POSITION);

    EXPECT_EQ(rect->impl->position.width + text->impl->position.width, POSITION.width);
    const auto PREVIOUS_TEXT_WIDTH = text->impl->position.width;

    text->rebuild()->text("Hello World Foo Bar Baz but longer")->commence();
    g_positioner->position(layout, POSITION);

    EXPECT_EQ(rect->impl->position.width + text->impl->position.width, POSITION.width);
    EXPECT_GT(text->impl->position.width, PREVIOUS_TEXT_WIDTH);

    text.reset();
    rect.reset();
    layout.reset();
}

TEST(Element, textSideBySide) {
    Tests::Tricks::createBackendSupport();

    const CBox POSITION = {0, 0, 300, 100};

    auto       text1  = CTextBuilder::begin()
                            ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {0.5, 1.0}})
                            ->text("First longish paragraph goes here. I love Hyprland it is the best.")
                            ->noEllipsize(true)
                            ->commence();
    auto       text2  = CTextBuilder::begin()
                            ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {0.5, 1.0}})
                            ->text("Second longish paragraph goes here. Who needs GTK and Qt when you have Hyprtoolkit?")
                            ->noEllipsize(true)
                            ->commence();
    auto       layout = CRowLayoutBuilder::begin()->commence();

    const auto NATURAL_HEIGHT = text1->preferredSize({0, 0})->y;

    layout->addChild(text1);
    layout->addChild(text2);

    g_positioner->position(layout, POSITION);

    ASSERT_EQ(layout->impl->position.width, POSITION.width);
    ASSERT_EQ(text1->impl->position.width, POSITION.width / 2);
    ASSERT_EQ(text2->impl->position.width, POSITION.width / 2);
    ASSERT_EQ(text1->impl->position.width, text2->impl->position.x);
    ASSERT_GT(text1->impl->position.height, NATURAL_HEIGHT);
    ASSERT_GT(text2->impl->position.height, NATURAL_HEIGHT);

    text1.reset();
    text2.reset();
    layout.reset();
}

TEST(Element, textShrinkingThenGrowing) {
    Tests::Tricks::createBackendSupport();

    // This container is necessary because we need the text to auto size itself
    // if we position it directly, the text sizing code is never run
    auto container = CNullBuilder::begin()->commence();
    auto text      = CTextBuilder::begin()->text("First longish paragraph goes here. I love Hyprland it is the best.")->commence();

    container->addChild(text);

    const auto NATURAL_WIDTH = text->preferredSize({0, 0})->x;
    const auto CLAMPED_WIDTH = std::floor(NATURAL_WIDTH * 3 / 4);

    g_positioner->position(container, {0, 0, CLAMPED_WIDTH, 100});
    ASSERT_LE(text->impl->position.width, CLAMPED_WIDTH);

    g_positioner->position(container, {0, 0, NATURAL_WIDTH * 2, 100});
    ASSERT_EQ(text->impl->position.width, NATURAL_WIDTH);

    container.reset();
    text.reset();
}

TEST(Element, textChangingSize) {
    Tests::Tricks::createBackendSupport();

    auto       text = CTextBuilder::begin()->text("First longish paragraph goes here. I love Hyprland it is the best.")->commence();

    const auto FIRST_SIZE = text->preferredSize({0, 0});

    text->rebuild()->fontSize(CFontSize::HT_FONT_H1)->commence();

    const auto SECOND_SIZE = text->preferredSize({0, 0});

    ASSERT_GT(SECOND_SIZE->x, FIRST_SIZE->x);
    ASSERT_GT(SECOND_SIZE->y, FIRST_SIZE->y);

    text.reset();
}

TEST(Element, textChangingContent) {
    Tests::Tricks::createBackendSupport();

    auto       text = CTextBuilder::begin()->text("First longish paragraph goes here.")->commence();

    const auto FIRST_SIZE = text->preferredSize({0, 0});

    text->rebuild()->text("First longish paragraph goes here but event longer")->commence();

    const auto SECOND_SIZE = text->preferredSize({0, 0});

    ASSERT_GT(SECOND_SIZE->x, FIRST_SIZE->x);

    text.reset();
}

TEST(Element, textClampSize) {
    Tests::Tricks::createBackendSupport();

    auto       text = CTextBuilder::begin()->text("First longish paragraph goes here.")->commence();

    const auto NATURAL_SIZE  = text->preferredSize({0, 0});
    const auto CLAMPED_WIDTH = std::floor(NATURAL_SIZE->x * 3 / 4);

    text->rebuild()->clampSize({CLAMPED_WIDTH, -1.0})->commence();

    ASSERT_LE(text->preferredSize({0, 0})->x, CLAMPED_WIDTH);

    text.reset();
}

TEST(Element, textCharPosition) {
    Tests::Tricks::createBackendSupport();

    auto text = CTextBuilder::begin()->text("First longish paragraph goes here.")->commence();

    ASSERT_EQ(text->m_impl->getCursorPos(0), 0);
    ASSERT_GT(text->m_impl->getCursorPos(1), 0);
    ASSERT_GT(text->m_impl->getCursorPos(1000), 0);

    text->rebuild()->text("")->commence();

    ASSERT_EQ(text->m_impl->getCursorPos(0), 0);
    ASSERT_EQ(text->m_impl->getCursorPos(1), 0);

    text.reset();
}

TEST(Element, textOffsetsLandOnCharacters) {
    Tests::Tricks::createBackendSupport();

    const auto text = CTextBuilder::begin()->text("éa")->commence();

    const auto E = text->m_impl->getCharBox(0);
    const auto A = text->m_impl->getCharBox(2);
    ASSERT_GT(E.w, 0);

    EXPECT_EQ(text->m_impl->vecToOffset({E.x + (E.w * 0.1), E.h / 2}), 0);
    EXPECT_EQ(text->m_impl->vecToOffset({E.x + (E.w * 0.9), E.h / 2}), 2); // é is two bytes
    EXPECT_EQ(text->m_impl->vecToOffset({A.x + (A.w * 0.1), A.h / 2}), 2);
    EXPECT_EQ(text->m_impl->vecToOffset({A.x + (A.w * 0.9), A.h / 2}), 3);
}
