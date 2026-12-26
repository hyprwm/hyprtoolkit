#include <gtest/gtest.h>

#include <element/text/Text.hpp>
#include <element/textbox/Textbox.hpp>
#include <hyprtoolkit/core/Backend.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <layout/Positioner.hpp>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "../tricks/Tricks.hpp"
#include "core/BackendContext.hpp"
#include "element/Element.hpp"
#include "hyprtoolkit/core/Input.hpp"

using namespace Hyprtoolkit;
using namespace Hyprutils::Math;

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

// answers reads only when told to, like a slow app that copied something
class CSlowClipboard final : public IClipboard {
  public:
    void setText(const std::string& text) override {
        ;
    }

    std::string getText() override {
        ADD_FAILURE() << "reading the clipboard blocks";
        return {};
    }

    std::vector<std::string> mimeTypes() override {
        return {"image/png", "UTF8_STRING"};
    }

    void receive(const std::string& mime, std::function<void(std::optional<std::string>&&)>&& fn) override {
        m_mime    = mime;
        m_pending = std::move(fn);
    }

    void answer(std::string&& text) {
        std::exchange(m_pending, nullptr)(std::move(text));
    }

    std::string                                       m_mime;
    std::function<void(std::optional<std::string>&&)> m_pending;
};

TEST(Element, textboxNavigation) {
    Tests::Tricks::createBackendSupport();

    auto textbox = CTextboxBuilder::begin()->defaultText("is 🧑‍🌾 the same as 🧑🌾?")->commence();

    EXPECT_EQ(textbox->cursorPos(), 0);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right});
    EXPECT_EQ(textbox->cursorPos(), 1);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right});
    EXPECT_EQ(textbox->cursorPos(), 7);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});
    EXPECT_EQ(textbox->cursorPos(), 36);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Left});
    EXPECT_EQ(textbox->cursorPos(), 35);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Left});
    EXPECT_EQ(textbox->cursorPos(), 31);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Left, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->cursorPos(), 27);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Left, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->cursorPos(), 24);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Home});
    EXPECT_EQ(textbox->cursorPos(), 0);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->cursorPos(), 2);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->cursorPos(), 14);

    textbox.reset();
}

TEST(Element, textboxEditing) {
    Tests::Tricks::createBackendSupport();

    auto textbox = CTextboxBuilder::begin()->defaultText("is 🧑‍🌾 the same as 🧑🌾?")->commence();

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete});
    EXPECT_EQ(textbox->currentText(), "🌾 the same as 🧑🌾?");

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->currentText(), " the same as 🧑🌾?");
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->currentText(), " same as 🧑🌾?");

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace});
    EXPECT_EQ(textbox->currentText(), " same as 🧑");

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->currentText(), " same as ");
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(textbox->currentText(), " same ");

    textbox.reset();
}

TEST(Element, textboxIgnoresReleases) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->defaultText("hello")->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace, .down = false});

    EXPECT_EQ(textbox->currentText(), "hell");
}

TEST(Element, textboxSubmits) {
    Tests::Tricks::createBackendSupport();

    std::vector<std::string> submitted;
    const auto               onSubmit = [&submitted](SP<CTextboxElement> self, const std::string& text) {
        // replaces the callback that's running
        self->rebuild()->placeholder("done")->commence();
        self->setText("");
        submitted.emplace_back(text);
    };

    const auto textbox = CTextboxBuilder::begin()->defaultText("hello")->multiline(false)->onSubmit(onSubmit)->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Return, .utf8 = "\r"});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Return, .repeat = true, .utf8 = "\r"});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_KP_Enter, .utf8 = "\r"});
    EXPECT_EQ(submitted, (std::vector<std::string>{"hello", ""}));
    EXPECT_EQ(textbox->currentText(), "");

    // Enter is text here
    textbox->rebuild()->multiline(true)->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Return, .utf8 = "\r"});
    EXPECT_EQ(submitted.size(), 2);
    EXPECT_EQ(textbox->currentText(), "\n");
}

TEST(Element, textboxSubmitsOnEnterLikeAChat) {
    Tests::Tricks::createBackendSupport();

    std::vector<std::string> submitted;
    const auto               textbox = CTextboxBuilder::begin()
                                           ->defaultText("hi")
                                           ->submitOnEnter(true)
                                           ->onSubmit([&submitted](SP<CTextboxElement>, const std::string& text) { submitted.emplace_back(text); })
                                           ->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Return, .utf8 = "\r", .modMask = Input::HT_MODIFIER_SHIFT});
    EXPECT_TRUE(submitted.empty());
    EXPECT_EQ(textbox->currentText(), "hi\n");

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Return, .utf8 = "\r"});
    EXPECT_EQ(submitted, (std::vector<std::string>{"hi\n"}));
    EXPECT_EQ(textbox->currentText(), "hi\n");
}

TEST(Element, textboxLetsPastesBeHandled) {
    Tests::Tricks::createBackendSupport();

    const auto clipboard         = makeShared<CSlowClipboard>();
    g_backendServices            = makeUnique<SBackendServices>(makeDefaultBackendServices());
    g_backendServices->clipboard = clipboard;

    std::vector<std::string> offered;
    bool                     handle  = true;
    const auto               textbox = CTextboxBuilder::begin()
                                           ->onPaste([&](SP<CTextboxElement>, const std::vector<std::string>& mimes) {
                                 offered = mimes;
                                 return handle;
                                           })
                                           ->commence();

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_v, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(offered, (std::vector<std::string>{"image/png", "UTF8_STRING"}));
    EXPECT_FALSE(clipboard->m_pending);

    // not ours, so it's text as usual
    handle = false;
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_v, .modMask = Input::HT_MODIFIER_CTRL});
    ASSERT_TRUE(clipboard->m_pending);
    clipboard->answer("text");
    EXPECT_EQ(textbox->currentText(), "text");

    g_backendServices.reset();
}

TEST(Element, textboxSelectionCanBeSet) {
    Tests::Tricks::createBackendSupport();

    using Selection = std::tuple<ssize_t, ssize_t>;

    const auto textbox = CTextboxBuilder::begin()->defaultText("zażółć.txt")->multiline(false)->commence();
    const auto STEM    = std::string{"zażółć"}.length();

    textbox->setSelection(0, STEM);
    EXPECT_EQ(textbox->selection(), Selection(0, STEM));
    EXPECT_EQ(textbox->cursorPos(), STEM);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_b, .utf8 = "b"});
    EXPECT_EQ(textbox->currentText(), "b.txt");

    // backwards and out of bounds
    textbox->setSelection(100, 1);
    EXPECT_EQ(textbox->selection(), Selection(1, 5));

    textbox->setSelection(2, 2);
    EXPECT_EQ(textbox->selection(), Selection(-1, -1));
    EXPECT_EQ(textbox->cursorPos(), 2);

    // never in the middle of a character
    textbox->setText("żż");
    textbox->setSelection(1, 3);
    EXPECT_EQ(textbox->selection(), Selection(0, 2));

    textbox->selectAll();
    EXPECT_EQ(textbox->selection(), Selection(0, 4));
}

TEST(Element, textboxDeletesSelectionAtTheEdges) {
    Tests::Tricks::createBackendSupport();

    // select all leaves the cursor at the end, where there's nothing after it to delete
    auto textbox = CTextboxBuilder::begin()->defaultText("hello")->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_a, .modMask = Input::HT_MODIFIER_CTRL});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Delete});
    EXPECT_EQ(textbox->currentText(), "");

    // and a selection made backwards leaves it at the start
    textbox = CTextboxBuilder::begin()->defaultText("hello")->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right, .modMask = Input::HT_MODIFIER_CTRL});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Left, .modMask = Input::HT_MODIFIER_CTRL_SHIFT});
    EXPECT_EQ(textbox->cursorPos(), 0);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_BackSpace});
    EXPECT_EQ(textbox->currentText(), "");
}

TEST(Element, textboxShortcutsAreNotText) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->commence();

    for (const uint32_t mod : {Input::HT_MODIFIER_CTRL, Input::HT_MODIFIER_ALT, Input::HT_MODIFIER_META}) {
        textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_z, .utf8 = "z", .modMask = mod});
        EXPECT_EQ(textbox->currentText(), "");
    }

    // these do type: shift, caps lock, num lock and AltGr
    for (const uint32_t mod : {Input::HT_MODIFIER_SHIFT, Input::HT_MODIFIER_CAPS, Input::HT_MODIFIER_MOD2, Input::HT_MODIFIER_MOD5}) {
        textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_z, .utf8 = "z", .modMask = mod});
    }
    EXPECT_EQ(textbox->currentText(), "zzzz");
}

TEST(Element, textboxDoesNotCopyPasswords) {
    Tests::Tricks::createBackendSupport();

    const auto clipboard         = makeShared<CRecordingClipboard>();
    g_backendServices            = makeUnique<SBackendServices>(makeDefaultBackendServices());
    g_backendServices->clipboard = clipboard;

    const auto textbox = CTextboxBuilder::begin()->defaultText("hunter2")->password(true)->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_a, .modMask = Input::HT_MODIFIER_CTRL});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_c, .modMask = Input::HT_MODIFIER_CTRL});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_x, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(clipboard->m_text, "");
    EXPECT_EQ(textbox->currentText(), "hunter2");

    // revealed, it's on screen anyways
    textbox->setPassword(false);
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_c, .modMask = Input::HT_MODIFIER_CTRL});
    EXPECT_EQ(clipboard->m_text, "hunter2");

    g_backendServices.reset();
}

TEST(Element, textboxPastesWithoutWaiting) {
    Tests::Tricks::createBackendSupport();

    const auto clipboard         = makeShared<CSlowClipboard>();
    g_backendServices            = makeUnique<SBackendServices>(makeDefaultBackendServices());
    g_backendServices->clipboard = clipboard;

    const auto textbox = CTextboxBuilder::begin()->defaultText("ab")->multiline(false)->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_v, .modMask = Input::HT_MODIFIER_CTRL});

    EXPECT_EQ(clipboard->m_mime, "UTF8_STRING");
    EXPECT_EQ(textbox->currentText(), "ab");

    // single line, so only the first one
    clipboard->answer("xy\nz");
    EXPECT_EQ(textbox->currentText(), "axyb");
    EXPECT_EQ(textbox->cursorPos(), 3);

    g_backendServices.reset();
}

TEST(Element, textboxTextIsNotMarkup) {
    Tests::Tricks::createBackendSupport();

    // textbox -> bg -> bgInnerCont -> text
    const auto textbox = CTextboxBuilder::begin()->defaultText("a <b>x</b> &lt;")->commence();
    const auto label   = dynamicPointerCast<CTextElement>(textbox->impl->children.at(0)->impl->children.at(0)->impl->children.at(0));
    ASSERT_TRUE(label);

    const auto DISPLAYED = [&label] { return std::string{pango_layout_get_text(label->m_impl->pangoData.layout)}; };

    EXPECT_EQ(DISPLAYED(), "a <b>x</b> &lt;");

    // the preedit is underlined by us, but it's still the user's text
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Right});
    SP<IElement>{textbox}->imCommitNewText("<u>&");
    EXPECT_EQ(DISPLAYED(), "a<u>& <b>x</b> &lt;");

    SP<IElement>{textbox}->imApplyText();
    EXPECT_EQ(DISPLAYED(), "a<u>& <b>x</b> &lt;");
    EXPECT_EQ(textbox->currentText(), "a<u>& <b>x</b> &lt;");
}

TEST(Element, textboxIMTextReplacesSelection) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->defaultText("hello")->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_a, .modMask = Input::HT_MODIFIER_CTRL});

    SP<IElement>{textbox}->imCommitNewText("日本");
    EXPECT_EQ(textbox->currentText(), "hello");

    SP<IElement>{textbox}->imApplyText();
    EXPECT_EQ(textbox->currentText(), "日本");
    EXPECT_EQ(textbox->cursorPos(), 6);
    EXPECT_EQ(textbox->selection(), (std::tuple<ssize_t, ssize_t>{-1, -1}));
}

TEST(Element, textBoxNewLines) {
    Tests::Tricks::createBackendSupport();

    auto textbox = CTextboxBuilder::begin()->defaultText("I am on the first line!")->multiline(true)->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.utf8 = "\r"});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.utf8 = "\n"});
    EXPECT_EQ(textbox->currentText(), "I am on the first line!\n\n");
    textbox.reset();

    textbox = CTextboxBuilder::begin()->defaultText("I am on the first line!")->multiline(false)->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.utf8 = "\r"});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.utf8 = "\n"});
    EXPECT_EQ(textbox->currentText(), "I am on the first line!");
    textbox.reset();
}

TEST(Element, textboxRebuildUpdatesEyeIcon) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->commence();
    const auto bg      = textbox->impl->children.at(0);
    ASSERT_EQ(bg->impl->children.size(), 1);

    textbox->rebuild()->eyeIcon(true)->commence();
    EXPECT_EQ(bg->impl->children.size(), 2);

    textbox->rebuild()->eyeIcon(false)->commence();
    EXPECT_EQ(bg->impl->children.size(), 1);
}

TEST(Element, textboxRebuildClampsEditingState) {
    Tests::Tricks::createBackendSupport();

    const auto textbox = CTextboxBuilder::begin()->defaultText("abcdef")->commence();
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_End});
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_Left, .modMask = Input::HT_MODIFIER_SHIFT});
    EXPECT_EQ(textbox->selection(), (std::tuple<ssize_t, ssize_t>{5, 6}));

    textbox->rebuild()->defaultText("x")->commence();
    EXPECT_EQ(textbox->cursorPos(), 1);
    EXPECT_EQ(textbox->selection(), (std::tuple<ssize_t, ssize_t>{-1, -1}));
}

TEST(Element, textboxCallbackOnlyReportsUserEdits) {
    Tests::Tricks::createBackendSupport();

    size_t      edits = 0;
    std::string editedText;
    const auto  textbox = CTextboxBuilder::begin()
                              ->defaultText("initial")
                              ->onTextEdited([&](SP<CTextboxElement>, const std::string& text) {
                                 ++edits;
                                 editedText = text;
                              })
                              ->commence();

    EXPECT_EQ(edits, 0);
    textbox->rebuild()->placeholder("placeholder")->commence();
    textbox->setText("set");
    EXPECT_EQ(edits, 0);

    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.utf8 = "x"});
    EXPECT_EQ(edits, 1);
    EXPECT_EQ(editedText, "xset");
}

TEST(Element, textboxEditsAtTheCursor) {
    Tests::Tricks::createBackendSupport();

    size_t     edits   = 0;
    const auto textbox = CTextboxBuilder::begin()->defaultText("2+2")->onTextEdited([&](SP<CTextboxElement>, const std::string&) { ++edits; })->commence();

    textbox->setSelection(1, 2);
    textbox->insertText("×");
    EXPECT_EQ(textbox->currentText(), "2×2");
    EXPECT_EQ(textbox->cursorPos(), 3);

    textbox->eraseBackwards();
    EXPECT_EQ(textbox->currentText(), "22");
    EXPECT_EQ(textbox->cursorPos(), 1);

    textbox->setSelection(0, 2);
    textbox->eraseBackwards();
    EXPECT_EQ(textbox->currentText(), "");

    // nothing before the cursor
    textbox->eraseBackwards();
    EXPECT_EQ(textbox->currentText(), "");

    EXPECT_EQ(edits, 0);
}

// a single-line textbox vertically centers its text, so the selection highlight must be
// centered too. regression test for the highlight sitting above the glyphs.
TEST(Element, textboxSingleLineSelectionVCentered) {
    Tests::Tricks::createBackendSupport();

    const CBox area = {{}, {300, 40}};

    auto       root    = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {area.w, area.h}})->commence();
    auto       textbox = CTextboxBuilder::begin()->defaultText("hunter2pw")->multiline(false)->commence();
    root->addChild(textbox);

    g_positioner->position(root, area);
    g_positioner->positionChildren(root);

    // select everything, then re-run the positioner so the freshly added highlight gets a box
    textbox->impl->m_externalEvents.key.emit(Input::SKeyboardKeyEvent{.xkbKeysym = XKB_KEY_A, .modMask = Input::HT_MODIFIER_CTRL});
    g_positioner->position(root, area);
    g_positioner->positionChildren(root);

    // walk to the highlight: textbox -> bg -> bgInnerCont -> selectBgCont -> selectBg.
    // selectBgCont is the inner child that itself holds children (the text element has none).
    auto         bg      = textbox->impl->children.at(0);
    auto         bgInner = bg->impl->children.at(0);

    SP<IElement> selectCont;
    for (auto& c : bgInner->impl->children) {
        if (!c->impl->children.empty())
            selectCont = c;
    }
    ASSERT_TRUE(selectCont);
    ASSERT_FALSE(selectCont->impl->children.empty());

    const auto selBox = selectCont->impl->children.at(0)->impl->position;
    const auto tbBox  = textbox->impl->position;

    EXPECT_GT(selBox.w, 0.F); // the highlight spans the selected text
    EXPECT_GT(selBox.h, 0.F);
    // the highlight's vertical center lands on the textbox's vertical center
    EXPECT_NEAR(selBox.y + selBox.h / 2.F, tbBox.y + tbBox.h / 2.F, 1.5F);

    textbox.reset();
}

TEST(Element, textboxAutoHeightFitsItsText) {
    Tests::Tricks::createBackendSupport();

    const Vector2D PARENT  = {200, 500};
    auto           textbox = CTextboxBuilder::begin()->placeholder("Say something")->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_AUTO, {1, 1}})->commence();

    // as a layout sees it
    const auto HEIGHT = [](const SP<IElement>& element, const Vector2D& parent) { return element->preferredSize(parent)->y; };

    const auto LINE = HEIGHT(textbox, PARENT);
    EXPECT_GT(LINE, 0);
    EXPECT_LT(LINE, PARENT.y);
    EXPECT_EQ(SP<IElement>{textbox}->preferredSize(PARENT)->x, PARENT.x);

    // one line of text is as tall as the placeholder
    textbox->setText("hello");
    EXPECT_EQ(HEIGHT(textbox, PARENT), LINE);

    textbox->setText("one\ntwo\nthree");
    EXPECT_GT(HEIGHT(textbox, PARENT), LINE * 2);

    // a set height is kept
    auto fixed = CTextboxBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_ABSOLUTE, {1, 64}})->commence();
    fixed->setText("one\ntwo\nthree\nfour\nfive");
    EXPECT_EQ(HEIGHT(fixed, PARENT), 64);
}
