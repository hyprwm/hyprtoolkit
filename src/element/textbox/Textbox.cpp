#include "Textbox.hpp"

#include <hyprtoolkit/core/Markup.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/Null.hpp>
#include <tuple>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <pango/pangocairo.h>

#include "../../layout/Positioner.hpp"
#include "../../renderer/Renderer.hpp"
#include "../../window/ToolkitWindow.hpp"
#include "../../core/InternalBackend.hpp"
#include "../../core/BackendContext.hpp"
#include "../Element.hpp"
#include "../text/Text.hpp"
#include "../../helpers/UTF8.hpp"
#include "../../helpers/Clipboard.hpp"

using namespace Hyprtoolkit;

SP<CTextboxElement> CTextboxElement::create(const STextboxData& data) {
    auto p          = SP<CTextboxElement>(new CTextboxElement(data));
    p->impl->self   = p;
    p->m_impl->self = p;
    p->init();
    return p;
}

CTextboxElement::CTextboxElement(const STextboxData& data) : IElement(), m_impl(makeUnique<STextboxImpl>()) {
    m_impl->data = data;
}

void CTextboxElement::init() {
    m_impl->text = CTextBuilder::begin()
                       ->text(std::string{m_impl->data.text})
                       ->fontSize(CFontSize{m_impl->data.fontSize})
                       ->color([] { return g_palette->m_colors.text; })
                       ->callback([this] {
                           if (impl->window)
                               impl->window->scheduleReposition(impl->self);
                       })
                       ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                       ->commence();

    m_impl->placeholder = CTextBuilder::begin()
                              ->text(std::string{m_impl->data.placeholder})
                              ->fontSize(CFontSize{m_impl->data.fontSize})
                              ->color([] { return g_palette->m_colors.text.darken(0.4F); })
                              ->callback([this] {
                                  if (impl->window)
                                      impl->window->scheduleReposition(impl->self);
                              })
                              ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                              ->commence();

    m_impl->bg = CRectangleBuilder::begin()
                     ->color([] { return g_palette->m_colors.base; })
                     ->rounding(g_palette->m_vars.smallRounding)
                     ->borderColor([] { return g_palette->m_colors.alternateBase; })
                     ->borderThickness(1)
                     ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                     ->commence();

    m_impl->bgInnerCont = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    m_impl->bgInnerCont->setMargin(3);

    m_impl->selectBgCont = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
    m_impl->selectBgCont->setPositionMode(HT_POSITION_ABSOLUTE);

    m_impl->cursorCont = CNullBuilder::begin()->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 0.8F}})->commence();
    m_impl->cursor =
        CRectangleBuilder::begin()->color([] { return g_palette->m_colors.text; })->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();

    m_impl->cursorCont->setPositionMode(HT_POSITION_ABSOLUTE);
    if (!m_impl->data.multiline)
        m_impl->cursorCont->setPositionFlag(HT_POSITION_FLAG_VCENTER, true);
    m_impl->cursor->setPositionMode(HT_POSITION_ABSOLUTE);

    m_impl->placeholder->setPositionMode(HT_POSITION_ABSOLUTE);
    if (!m_impl->data.multiline)
        m_impl->placeholder->setPositionFlag(HT_POSITION_FLAG_VCENTER, true);
    m_impl->text->setPositionMode(HT_POSITION_ABSOLUTE);
    if (!m_impl->data.multiline)
        m_impl->text->setPositionFlag(HT_POSITION_FLAG_VCENTER, true);

    m_impl->listeners.mouseMove = impl->m_externalEvents.mouseMove.listen([this](Vector2D pos) {
        m_impl->lastCursorPos = pos;
        if (!m_impl->eyeBg)
            return;
        const bool IN_EYE = pos.x >= impl->position.w - STextboxImpl::EYE_W;
        if (IN_EYE == m_impl->eyeHover)
            return;
        m_impl->eyeHover = IN_EYE;
        m_impl->eyeText
            ->rebuild() //
            ->color([hover = IN_EYE] { return hover ? g_palette->m_colors.text : g_palette->m_colors.text.darken(0.4F); })
            ->commence();
    });

    m_impl->listeners.mouseLeave = impl->m_externalEvents.mouseLeave.listen([this] {
        if (!m_impl->eyeBg || !m_impl->eyeHover)
            return;
        m_impl->eyeHover = false;
        m_impl->eyeText
            ->rebuild() //
            ->color([] { return g_palette->m_colors.text.darken(0.4F); })
            ->commence();
    });

    m_impl->listeners.mouseButton = impl->m_externalEvents.mouseButton.listen([this](Input::eMouseButton button, bool down) {
        if (!down)
            return;
        if (m_impl->eyeBg && m_impl->lastCursorPos.x >= impl->position.w - STextboxImpl::EYE_W) {
            m_impl->data.password = !m_impl->data.password;
            m_impl->updateLabel();
            m_impl->updateEyeSymbol();
        } else {
            m_impl->focusCursorAtClickedChar();
        }
    });

    m_impl->listeners.enter = impl->m_externalEvents.keyboardEnter.listen([this] {
        m_impl->bgInnerCont->addChild(m_impl->cursorCont);
        if (impl->window)
            impl->window->setIMTo(impl->position, m_impl->data.text, m_impl->inputState.cursor);
        m_impl->bg->rebuild()->borderColor([] { return g_palette->m_colors.alternateBase.brighten(0.5F); })->commence();
        m_impl->notifyFocus(true);
    });

    m_impl->listeners.leave = impl->m_externalEvents.keyboardLeave.listen([this] {
        m_impl->bgInnerCont->removeChild(m_impl->cursorCont);
        if (impl->window)
            impl->window->resetIM();
        m_impl->bg->rebuild()->borderColor([] { return g_palette->m_colors.alternateBase; })->commence();
        m_impl->notifyFocus(false);
    });

    m_impl->listeners.key = impl->m_externalEvents.key.listen([this](const Input::SKeyboardKeyEvent& ev) {
        if (!ev.down)
            return;

        if (ev.xkbKeysym == XKB_KEY_BackSpace) {
            if (m_impl->hasSelect()) {
                m_impl->removeSelectedText();
                m_impl->updateLabel(true);
                return;
            }

            if (m_impl->inputState.cursor == 0)
                return;

            if ((ev.modMask & Input::HT_MODIFIER_CTRL_SHIFT) == Input::HT_MODIFIER_CTRL_SHIFT)
                m_impl->inputState.selectBegin = m_impl->moveLineBackwards();
            else if (ev.modMask & Input::HT_MODIFIER_CTRL)
                m_impl->inputState.selectBegin = m_impl->moveWordBackwards();
            else
                m_impl->inputState.selectBegin = m_impl->moveCharBackwards();
            m_impl->inputState.selectEnd = m_impl->inputState.cursor;
            m_impl->inputState.cursor    = m_impl->inputState.selectBegin;
            m_impl->removeSelectedText();
            m_impl->updateLabel(true);
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Delete) {
            if (m_impl->hasSelect()) {
                m_impl->removeSelectedText();
                m_impl->updateLabel(true);
                return;
            }

            if (m_impl->inputState.cursor == m_impl->data.text.length())
                return;

            m_impl->inputState.selectBegin = m_impl->inputState.cursor;
            if ((ev.modMask & Input::HT_MODIFIER_CTRL_SHIFT) == Input::HT_MODIFIER_CTRL_SHIFT)
                m_impl->inputState.selectEnd = m_impl->moveLineForwards();
            else if (ev.modMask & Input::HT_MODIFIER_CTRL)
                m_impl->inputState.selectEnd = m_impl->moveWordForwards();
            else
                m_impl->inputState.selectEnd = m_impl->moveCharForwards();
            m_impl->inputState.cursor = m_impl->inputState.selectBegin;
            m_impl->removeSelectedText();
            m_impl->updateLabel(true);
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Left) {
            if (m_impl->inputState.cursor == 0)
                return;

            const auto oldCursorPos = m_impl->inputState.cursor;
            if (ev.modMask & Input::HT_MODIFIER_CTRL)
                m_impl->inputState.cursor = m_impl->moveWordBackwards();
            else
                m_impl->inputState.cursor = m_impl->moveCharBackwards();

            if (ev.modMask & Input::HT_MODIFIER_SHIFT) {
                if (!m_impl->hasSelect()) {
                    m_impl->inputState.selectBegin = m_impl->inputState.cursor;
                    m_impl->inputState.selectEnd   = oldCursorPos;
                } else {
                    if (sc<ssize_t>(oldCursorPos) == m_impl->inputState.selectEnd)
                        m_impl->inputState.selectEnd = m_impl->inputState.cursor;
                    else
                        m_impl->inputState.selectBegin = m_impl->inputState.cursor;
                    const auto selectBegin         = std::min(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    const auto selectEnd           = std::max(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    m_impl->inputState.selectBegin = selectBegin;
                    m_impl->inputState.selectEnd   = selectEnd;
                }
                m_impl->updateSelect();
            } else if (m_impl->hasSelect()) {
                m_impl->inputState.cursor = m_impl->inputState.selectBegin;
                m_impl->clearSelect();
            }

            m_impl->updateCursor();
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Right) {
            if (m_impl->inputState.cursor == m_impl->data.text.length())
                return;

            const auto oldCursorPos = m_impl->inputState.cursor;

            if (ev.modMask & Input::HT_MODIFIER_CTRL)
                m_impl->inputState.cursor = m_impl->moveWordForwards();
            else
                m_impl->inputState.cursor = m_impl->moveCharForwards();

            if (ev.modMask & Input::HT_MODIFIER_SHIFT) {
                if (!m_impl->hasSelect()) {
                    m_impl->inputState.selectBegin = oldCursorPos;
                    m_impl->inputState.selectEnd   = m_impl->inputState.cursor;
                } else {
                    if (sc<ssize_t>(oldCursorPos) == m_impl->inputState.selectEnd)
                        m_impl->inputState.selectEnd = m_impl->inputState.cursor;
                    else
                        m_impl->inputState.selectBegin = m_impl->inputState.cursor;
                    const auto selectBegin         = std::min(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    const auto selectEnd           = std::max(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    m_impl->inputState.selectBegin = selectBegin;
                    m_impl->inputState.selectEnd   = selectEnd;
                }
                m_impl->updateSelect();
            } else if (m_impl->hasSelect()) {
                m_impl->inputState.cursor = m_impl->inputState.selectEnd;
                m_impl->clearSelect();
            }

            m_impl->updateCursor();
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Up) {
            if (!m_impl->data.multiline)
                return;

            const auto oldCursorPos = m_impl->inputState.cursor;
            const auto CHARBOX      = m_impl->text->m_impl->getCharBox(m_impl->srcToDisplay(m_impl->inputState.cursor));
            const auto SCALE        = m_impl->self->impl->window ? m_impl->self->impl->window->scale() : 1.F;

            // move up by one line height, using the left edge of the character box
            Vector2D targetPos = {CHARBOX.x, CHARBOX.y - (CHARBOX.h / 2.F)};
            targetPos          = targetPos * SCALE;

            auto newOffset = m_impl->text->m_impl->vecToOffset(targetPos);
            if (newOffset.has_value())
                m_impl->inputState.cursor = std::min(m_impl->displayToSrc(*newOffset), m_impl->data.text.length());

            if (ev.modMask & Input::HT_MODIFIER_SHIFT) {
                if (!m_impl->hasSelect()) {
                    m_impl->inputState.selectBegin = m_impl->inputState.cursor;
                    m_impl->inputState.selectEnd   = oldCursorPos;
                } else {
                    if (sc<ssize_t>(oldCursorPos) == m_impl->inputState.selectEnd)
                        m_impl->inputState.selectEnd = m_impl->inputState.cursor;
                    else
                        m_impl->inputState.selectBegin = m_impl->inputState.cursor;
                    const auto selectBegin         = std::min(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    const auto selectEnd           = std::max(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    m_impl->inputState.selectBegin = selectBegin;
                    m_impl->inputState.selectEnd   = selectEnd;
                }
                m_impl->updateSelect();
            } else if (m_impl->hasSelect()) {
                m_impl->inputState.cursor = m_impl->inputState.selectBegin;
                m_impl->clearSelect();
            }

            m_impl->updateCursor();
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Down) {
            if (!m_impl->data.multiline)
                return;

            const auto oldCursorPos = m_impl->inputState.cursor;
            const auto CHARBOX      = m_impl->text->m_impl->getCharBox(m_impl->srcToDisplay(m_impl->inputState.cursor));
            const auto SCALE        = m_impl->self->impl->window ? m_impl->self->impl->window->scale() : 1.F;

            // move down by one line height, using the left edge of the character box
            Vector2D targetPos = {CHARBOX.x, CHARBOX.y + (CHARBOX.h * 1.5F)};
            targetPos          = targetPos * SCALE;

            auto newOffset = m_impl->text->m_impl->vecToOffset(targetPos);
            if (newOffset.has_value())
                m_impl->inputState.cursor = std::min(m_impl->displayToSrc(*newOffset), m_impl->data.text.length());

            if (ev.modMask & Input::HT_MODIFIER_SHIFT) {
                if (!m_impl->hasSelect()) {
                    m_impl->inputState.selectBegin = oldCursorPos;
                    m_impl->inputState.selectEnd   = m_impl->inputState.cursor;
                } else {
                    if (sc<ssize_t>(oldCursorPos) == m_impl->inputState.selectEnd)
                        m_impl->inputState.selectEnd = m_impl->inputState.cursor;
                    else
                        m_impl->inputState.selectBegin = m_impl->inputState.cursor;
                    const auto selectBegin         = std::min(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    const auto selectEnd           = std::max(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                    m_impl->inputState.selectBegin = selectBegin;
                    m_impl->inputState.selectEnd   = selectEnd;
                }
                m_impl->updateSelect();
            } else if (m_impl->hasSelect()) {
                m_impl->inputState.cursor = m_impl->inputState.selectEnd;
                m_impl->clearSelect();
            }

            m_impl->updateCursor();
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Home || ev.xkbKeysym == XKB_KEY_KP_Home) {
            m_impl->inputState.cursor = 0;
            m_impl->updateCursor();
            m_impl->clearSelect();
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_End || ev.xkbKeysym == XKB_KEY_KP_End) {
            m_impl->inputState.cursor = m_impl->data.text.length();
            m_impl->updateCursor();
            m_impl->clearSelect();
            return;
        }

        // Shift+Enter makes a new line where Enter submits
        const bool SUBMITS = !m_impl->data.multiline || (m_impl->data.submitOnEnter && !(ev.modMask & Input::HT_MODIFIER_SHIFT));

        if ((ev.xkbKeysym == XKB_KEY_Return || ev.xkbKeysym == XKB_KEY_KP_Enter) && SUBMITS) {
            if (ev.repeat || !m_impl->data.onSubmit)
                return;

            // copies, the callback can rebuild or drop us
            const auto ONSUBMIT = m_impl->data.onSubmit;
            const auto TEXT     = m_impl->data.text;
            ONSUBMIT(m_impl->self.lock(), TEXT);
            return;
        }

        if (ev.xkbKeysym == XKB_KEY_Escape) {
            if (impl->window)
                impl->window->unfocusKeyboard();

            m_impl->clearSelect();

            return;
        }

        if ((ev.xkbKeysym == XKB_KEY_A || ev.xkbKeysym == XKB_KEY_a) && ev.modMask & Input::HT_MODIFIER_CTRL) {
            selectAll();
            return;
        }

        if ((ev.xkbKeysym == XKB_KEY_C || ev.xkbKeysym == XKB_KEY_c) && (ev.modMask & Input::HT_MODIFIER_CTRL)) {
            // what's masked on screen doesn't belong in the clipboard
            if (!m_impl->data.password && m_impl->hasSelect() && g_backendServices && g_backendServices->clipboard) {
                const auto begin = std::min(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                const auto end   = std::max(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                g_backendServices->clipboard->setText(m_impl->data.text.substr(begin, end - begin));
            }
            return;
        }

        if ((ev.xkbKeysym == XKB_KEY_X || ev.xkbKeysym == XKB_KEY_x) && (ev.modMask & Input::HT_MODIFIER_CTRL)) {
            // what's masked on screen doesn't belong in the clipboard
            if (!m_impl->data.password && m_impl->hasSelect() && g_backendServices && g_backendServices->clipboard) {
                const auto begin = std::min(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                const auto end   = std::max(m_impl->inputState.selectBegin, m_impl->inputState.selectEnd);
                g_backendServices->clipboard->setText(m_impl->data.text.substr(begin, end - begin));
                m_impl->removeSelectedText();
                m_impl->updateLabel(true);
            }
            return;
        }

        if ((ev.xkbKeysym == XKB_KEY_V || ev.xkbKeysym == XKB_KEY_v) && (ev.modMask & Input::HT_MODIFIER_CTRL)) {
            if (!g_backendServices || !g_backendServices->clipboard)
                return;

            const auto CLIPBOARD = g_backendServices->clipboard;
            const auto MIMES     = CLIPBOARD->mimeTypes();

            // copies, the callback can rebuild or drop us
            const auto ONPASTE = m_impl->data.onPaste;
            const auto SELF    = m_impl->self.lock();
            if (ONPASTE && ONPASTE(SELF, MIMES))
                return;

            const auto MIME = Clipboard::textMimeOf(MIMES);
            if (!MIME)
                return;

            // not waiting for whoever copied it, they might take a while
            CLIPBOARD->receive(*MIME, [self = m_impl->self](std::optional<std::string>&& text) {
                if (self && text)
                    self->m_impl->paste(std::move(*text));
            });
            return;
        }

        if (ev.utf8.empty())
            return;

        // shortcuts we don't handle, not text
        if (ev.modMask & (Input::HT_MODIFIER_CTRL | Input::HT_MODIFIER_ALT | Input::HT_MODIFIER_META))
            return;

        // Enter comes in as a carriage return
        const bool NEWLINE = ev.utf8 == "\n" || ev.utf8 == "\r";

        if (NEWLINE && !m_impl->data.multiline)
            return;

        const std::string INPUT = NEWLINE ? "\n" : ev.utf8;

        m_impl->removeSelectedText();

        m_impl->data.text = m_impl->data.text.insert(m_impl->inputState.cursor, INPUT);
        m_impl->inputState.cursor += INPUT.length();
        m_impl->updateLabel(true);
    });

    m_impl->placeholder->setMargin(1);
    m_impl->text->setMargin(1);

    addChild(m_impl->bg);

    m_impl->bg->addChild(m_impl->bgInnerCont);

    m_impl->cursorCont->addChild(m_impl->cursor);
    m_impl->bg->impl->clipChildren = true;

    m_impl->updateEyeIcon();

    m_impl->updateLabel();

    impl->grouped = true;
}

std::string_view CTextboxElement::currentText() {
    return m_impl->data.text;
}

size_t CTextboxElement::cursorPos() const {
    return m_impl->inputState.cursor;
}

void CTextboxElement::setText(std::string text) {
    if (text == m_impl->data.text)
        return;

    m_impl->data.text         = std::move(text);
    m_impl->inputState.cursor = std::min(m_impl->inputState.cursor, m_impl->data.text.length());
    m_impl->clearSelect();
    m_impl->updateLabel();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void CTextboxElement::insertText(const std::string& text) {
    m_impl->removeSelectedText();

    m_impl->data.text.insert(m_impl->inputState.cursor, text);
    m_impl->inputState.cursor += text.length();
    m_impl->updateLabel();
}

void CTextboxElement::eraseBackwards() {
    if (!m_impl->hasSelect()) {
        if (m_impl->inputState.cursor == 0)
            return;

        m_impl->inputState.selectBegin = m_impl->moveCharBackwards();
        m_impl->inputState.selectEnd   = m_impl->inputState.cursor;
    }

    m_impl->removeSelectedText();
    m_impl->updateLabel();
}

void CTextboxElement::setPassword(bool password) {
    if (password == m_impl->data.password)
        return;

    m_impl->data.password = password;
    m_impl->updateLabel();
    m_impl->updateEyeSymbol();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

void STextboxImpl::updateEyeSymbol() {
    if (!eyeText)
        return;
    eyeText->rebuild()->text(std::string{data.password ? "" : ""})->commence();
}

void STextboxImpl::updateEyeIcon() {
    if (!data.eyeIcon) {
        if (eyeBg)
            bg->removeChild(eyeBg);
        eyeText.reset();
        eyeBg.reset();
        eyeHover = false;
        return;
    }

    if (eyeBg)
        return;

    eyeBg   = CRectangleBuilder::begin()
                  ->color([] { return CHyprColor{0.F, 0.F, 0.F, 0.F}; })
                  ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_PERCENT, {EYE_W, 1.F}})
                  ->commence();
    eyeText = CTextBuilder::begin()
                  ->text(std::string{data.password ? "" : ""})
                  ->color([] { return g_palette->m_colors.text.darken(0.4F); })
                  ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})
                  ->commence();
    eyeText->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    eyeText->setPositionFlag(IElement::HT_POSITION_FLAG_HCENTER, true);
    eyeText->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, true);
    eyeBg->addChild(eyeText);
    eyeBg->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    eyeBg->setPositionFlag(IElement::HT_POSITION_FLAG_RIGHT, true);
    eyeBg->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, true);
    bg->addChild(eyeBg);
}

std::tuple<ssize_t, ssize_t> CTextboxElement::selection() const {
    return {m_impl->inputState.selectBegin, m_impl->inputState.selectEnd};
}

void CTextboxElement::setSelection(size_t begin, size_t end) {
    const auto BEGIN = m_impl->clampToChar(std::min(begin, end));
    const auto END   = m_impl->clampToChar(std::max(begin, end));

    m_impl->inputState.cursor = END;

    if (BEGIN == END)
        m_impl->clearSelect();
    else {
        m_impl->inputState.selectBegin = BEGIN;
        m_impl->inputState.selectEnd   = END;
        m_impl->updateSelect();
    }

    m_impl->updateCursor();
}

void CTextboxElement::selectAll() {
    setSelection(0, m_impl->data.text.length());
}

void STextboxImpl::updateLabel(bool textEdited) {
    if (data.text.empty()) {
        bgInnerCont->removeChild(text);
        bgInnerCont->addChild(placeholder);
    } else {
        bgInnerCont->removeChild(placeholder);
        bgInnerCont->addChild(text);
    }

    // labels are markup, what the user types isn't
    const auto DISPLAYED = data.password ? std::string(UTF8::length(data.text), '*') : data.text;
    const auto CURSOR    = std::min(srcToDisplay(inputState.cursor), DISPLAYED.length());

    auto       fullLabel = Markup::escape(DISPLAYED.substr(0, CURSOR));
    if (!inputState.imText.empty())
        fullLabel += "<u>" + Markup::escape(inputState.imText) + "</u>";
    fullLabel += Markup::escape(DISPLAYED.substr(CURSOR));

    text->rebuild()->text(std::move(fullLabel))->commence();

    updateCursor();

    if (textEdited && data.onTextEdited)
        data.onTextEdited(self.lock(), data.text);
}

void CTextboxElement::imCommitNewText(const std::string& s) {
    m_impl->inputState.imText = s;
    m_impl->updateLabel();
}

void CTextboxElement::imApplyText() {
    m_impl->removeSelectedText();

    m_impl->data.text = m_impl->data.text.insert(m_impl->inputState.cursor, m_impl->inputState.imText);
    m_impl->inputState.cursor += m_impl->inputState.imText.length();
    m_impl->inputState.imText.clear();
    m_impl->updateLabel(true);
}

size_t STextboxImpl::srcToDisplay(size_t srcByte) const {
    return data.password ? UTF8::offsetToUTF8Len(data.text, srcByte) : srcByte;
}

size_t STextboxImpl::displayToSrc(size_t displayByte) const {
    return data.password ? UTF8::utf8ToOffset(data.text, displayByte) : displayByte;
}

void STextboxImpl::updateCursor() {
    inputState.cursor = std::clamp(inputState.cursor, (size_t)0, data.text.length());

    const auto  CHARBOX = text->m_impl->getCharBox(srcToDisplay(inputState.cursor));
    const float XPOS    = CHARBOX.x;

    if (data.multiline) {
        // For multiline, size the cursor to match the line height and position it at the character's Y position
        cursor->rebuild()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {1.F, CHARBOX.h}})->commence();
        cursor->setAbsolutePosition({XPOS, CHARBOX.y});
    } else {
        // For single-line, keep the cursor at 100% height and centered
        cursor->rebuild()->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_PERCENT, {1.F, 1.F}})->commence();
        cursor->setAbsolutePosition({XPOS, 0.F});
    }

    if (self->focused())
        self->impl->window->setIMTo(self->impl->position.copy().translate({std::clamp(XPOS, 0.F, sc<float>(self->impl->position.w)), 0.F}), data.text, inputState.cursor);

    g_positioner->repositionNeeded(cursor);
}

void CTextboxElement::focus(bool focus) {
    if (!impl->window)
        return;

    if (focus)
        impl->window->setKeyboardFocus(impl->self.lock());
    else if (impl->window->m_keyboardFocus == impl->self)
        impl->window->unfocusKeyboard();
}

bool CTextboxElement::focused() const {
    return impl->window && impl->window->m_keyboardFocus == impl->self;
}

void CTextboxElement::paint() {
    ;
}

void STextboxImpl::notifyFocus(bool focused) {
    if (!data.onFocusChanged)
        return;

    // a copy, the callback can rebuild us
    const auto ONFOCUSCHANGED = data.onFocusChanged;
    ONFOCUSCHANGED(self.lock(), focused);
}

void STextboxImpl::clearSelect() {
    inputState.selectBegin = -1;
    inputState.selectEnd   = -1;
    updateSelect();
}

void STextboxImpl::updateSelect() {
    for (auto& selectBg : selectBgs) {
        selectBgCont->removeChild(selectBg);
    }
    selectBgs.clear();

    if (inputState.selectBegin < 0) {
        bgInnerCont->removeChild(selectBgCont);
        return;
    }

    // get character boxes for selection start and end
    auto beginBox = text->m_impl->getCharBox(srcToDisplay(inputState.selectBegin));
    auto endBox   = text->m_impl->getCharBox(srcToDisplay(inputState.selectEnd));

    // check if selection spans multiple lines
    const float LINE_THRESHOLD = 1.F; // tolerance for Y position comparison
    bool        isMultiline    = std::abs(beginBox.y - endBox.y) > LINE_THRESHOLD;

    if (!isMultiline) {
        float width = endBox.x - beginBox.x;

        auto  selectBg = CRectangleBuilder::begin()
                             ->color([] {
                                auto x = g_palette->m_colors.accent.darken(0.4F);
                                x.a    = 0.5F;
                                return x;
                             })
                             ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {width, beginBox.h}})
                             ->commence();

        selectBg->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
        if (!data.multiline) {
            // single-line text is vertically centered (CTextElement::paint applies the VCENTER offset),
            // but getCharBox y is relative to the layout top, so center the highlight to land on the glyphs.
            selectBg->setPositionFlag(IElement::HT_POSITION_FLAG_VCENTER, true);
            selectBg->setAbsolutePosition(Vector2D{beginBox.x, 0.F});
        } else
            selectBg->setAbsolutePosition(Vector2D{beginBox.x, beginBox.y});

        selectBgCont->addChild(selectBg);
        selectBgs.push_back(selectBg);
    } else {
        // multiline selection - create rectangles for each line
        size_t currentOffset = inputState.selectBegin;
        auto   lineStartBox  = beginBox;

        while (currentOffset < (size_t)inputState.selectEnd) {
            // find the end of this line
            size_t lineEndOffset = currentOffset;
            auto   lineEndBox    = lineStartBox;

            // scan forward on this line until we hit a line break or end of selection
            for (size_t i = currentOffset + 1; i <= (size_t)inputState.selectEnd; i++) {
                auto nextBox = text->m_impl->getCharBox(srcToDisplay(i));

                // check if we moved to a new line
                if (std::abs(nextBox.y - lineStartBox.y) > LINE_THRESHOLD)
                    break;

                lineEndOffset = i;
                lineEndBox    = nextBox;
            }

            float width = lineEndBox.x - lineStartBox.x;

            if (width > 0) {
                auto selectBg = CRectangleBuilder::begin()
                                    ->color([] {
                                        auto x = g_palette->m_colors.accent.darken(0.4F);
                                        x.a    = 0.5F;
                                        return x;
                                    })
                                    ->size({CDynamicSize::HT_SIZE_ABSOLUTE, CDynamicSize::HT_SIZE_ABSOLUTE, {width, lineStartBox.h}})
                                    ->commence();

                selectBg->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
                selectBg->setAbsolutePosition(Vector2D{lineStartBox.x, lineStartBox.y});

                selectBgCont->addChild(selectBg);
                selectBgs.push_back(selectBg);
            }

            // move to the next line
            if (lineEndOffset >= (size_t)inputState.selectEnd)
                break;

            currentOffset = lineEndOffset + 1;
            if (currentOffset < (size_t)inputState.selectEnd)
                lineStartBox = text->m_impl->getCharBox(srcToDisplay(currentOffset));
        }
    }

    bgInnerCont->addChild(selectBgCont);
}

bool STextboxImpl::hasSelect() const {
    return inputState.selectBegin >= 0 && inputState.selectEnd >= 0 && inputState.selectBegin < inputState.selectEnd;
}

void STextboxImpl::removeSelectedText() {
    if (hasSelect()) {
        data.text         = data.text.substr(0, inputState.selectBegin) + data.text.substr(inputState.selectEnd);
        inputState.cursor = inputState.selectBegin;
        clearSelect();
    }
}

void STextboxImpl::paste(std::string text) {
    if (!data.multiline) {
        if (auto nl = text.find('\n'); nl != std::string::npos)
            text.resize(nl);
    }

    if (text.empty())
        return;

    removeSelectedText();

    // the text could've changed while it was read
    inputState.cursor = clampToChar(inputState.cursor);

    data.text.insert(inputState.cursor, text);
    inputState.cursor += text.length();
    updateLabel(true);
}

void STextboxImpl::focusCursorAtClickedChar() {
    const float SCALE     = self->impl->window ? self->impl->window->scale() : 1.F;
    const auto  DISPLAYED = text->m_impl->vecToOffset((lastCursorPos - (text->impl->position.pos() - self->impl->position.pos())) * SCALE);
    inputState.cursor     = DISPLAYED.has_value() ? displayToSrc(*DISPLAYED) : data.text.size();
    updateCursor();
    clearSelect();
}

size_t STextboxImpl::moveLineBackwards() const {
    if (inputState.cursor == 0)
        return inputState.cursor;

    auto newlineBeforeCursor = data.text.find_last_of('\n', inputState.cursor);
    newlineBeforeCursor      = newlineBeforeCursor == std::string::npos ? 0 : newlineBeforeCursor + 1;
    return newlineBeforeCursor;
}

size_t STextboxImpl::moveLineForwards() const {
    auto newlineAfterCursor = data.text.find_first_of('\n', inputState.cursor);
    newlineAfterCursor      = newlineAfterCursor == std::string::npos ? data.text.length() : newlineAfterCursor;
    return newlineAfterCursor;
}

size_t STextboxImpl::moveWordBackwards() const {
    if (inputState.cursor == 0)
        return inputState.cursor;

    // ignore spaces that are right behind the cursor
    auto searchStartPos = data.text.find_last_not_of(' ', inputState.cursor - 1);
    searchStartPos      = searchStartPos == std::string::npos ? 0 : searchStartPos;

    auto spaceBeforeCursor = data.text.find_last_of(' ', searchStartPos);
    spaceBeforeCursor      = spaceBeforeCursor == std::string::npos ? 0 : spaceBeforeCursor + 1;
    return spaceBeforeCursor;
}

size_t STextboxImpl::moveWordForwards() const {
    // ignore spaces that are right in front of the cursor
    auto searchStartPos = data.text.find_first_not_of(' ', inputState.cursor);
    searchStartPos      = searchStartPos == std::string::npos ? data.text.length() : searchStartPos + 1;

    auto spaceAfterCursor = data.text.find_first_of(' ', searchStartPos);
    spaceAfterCursor      = spaceAfterCursor == std::string::npos ? data.text.length() : spaceAfterCursor;
    return spaceAfterCursor;
}

size_t STextboxImpl::clampToChar(size_t byte) const {
    byte = std::min(byte, data.text.length());

    // in the middle of one, go to where it starts
    while (byte > 0 && byte < data.text.length() && (data.text[byte] & 0xC0) == 0x80) {
        --byte;
    }

    return byte;
}

size_t STextboxImpl::moveCharBackwards() const {
    if (inputState.cursor == 0)
        return inputState.cursor;
    return inputState.cursor - UTF8::codepointLenBefore(data.text, inputState.cursor);
}

size_t STextboxImpl::moveCharForwards() const {
    return inputState.cursor + UTF8::codepointLen(&data.text[inputState.cursor], data.text.length() - inputState.cursor);
}

void CTextboxElement::reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize) {
    IElement::reposition(box);

    if (!m_impl->firstAttachedPass && impl->window) {
        m_impl->firstAttachedPass = true;
        m_impl->updateLabel();
    }

    g_positioner->positionChildren(impl->self.lock());
}

SP<CTextboxBuilder> CTextboxElement::rebuild() {
    auto p       = SP<CTextboxBuilder>(new CTextboxBuilder());
    p->m_self    = p;
    p->m_data    = makeUnique<STextboxData>(m_impl->data);
    p->m_element = m_impl->self;
    return p;
}

void CTextboxElement::replaceData(const STextboxData& data) {
    const bool MULTILINE_CHANGED   = data.multiline != m_impl->data.multiline;
    const bool PLACEHOLDER_CHANGED = data.placeholder != m_impl->data.placeholder;
    const bool TEXT_CHANGED        = data.text != m_impl->data.text;

    m_impl->data = data;

    if (TEXT_CHANGED) {
        m_impl->inputState.cursor = std::min(m_impl->inputState.cursor, m_impl->data.text.length());
        m_impl->inputState.imText.clear();
        m_impl->clearSelect();
    }

    if (MULTILINE_CHANGED) {
        m_impl->cursorCont->setPositionFlag(HT_POSITION_FLAG_VCENTER, !data.multiline);
        m_impl->placeholder->setPositionFlag(HT_POSITION_FLAG_VCENTER, !data.multiline);
        m_impl->text->setPositionFlag(HT_POSITION_FLAG_VCENTER, !data.multiline);
    }

    if (PLACEHOLDER_CHANGED)
        m_impl->placeholder->rebuild()->text(std::string{data.placeholder})->commence();

    // there's no telling if it changed
    m_impl->text->rebuild()->fontSize(CFontSize{data.fontSize})->commence();
    m_impl->placeholder->rebuild()->fontSize(CFontSize{data.fontSize})->commence();

    m_impl->updateEyeIcon();
    m_impl->updateLabel();
    m_impl->updateEyeSymbol();

    if (impl->window)
        impl->window->scheduleReposition(impl->self);
}

Hyprutils::Math::Vector2D CTextboxElement::size() {
    return impl->position.size();
}

std::optional<Vector2D> CTextboxElement::preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow) {
    auto       size   = m_impl->data.size.calculate(parent, grow);
    const auto BOUNDS = m_impl->data.size.calculate(parent, true);

    // an auto height is as tall as the lines in it
    if (BOUNDS.y != -1)
        return size;

    const double WIDTH   = BOUNDS.x == -1 ? parent.x : BOUNDS.x;
    const double PADDING = m_impl->bgInnerCont->impl->margin * 2;
    const auto&  CONTENT = m_impl->data.text.empty() ? m_impl->placeholder : m_impl->text;

    size.y = std::ceil(CONTENT->measure(Vector2D{std::max(0.0, WIDTH - PADDING), 0.0}).y + PADDING);
    return size;
}

std::optional<Vector2D> CTextboxElement::minimumSize(const Hyprutils::Math::Vector2D& parent) {
    auto s = m_impl->data.size.calculate(parent, false);
    if (s.x != -1 && s.y != -1)
        return s;
    return Vector2D{0, 0};
}

std::optional<Vector2D> CTextboxElement::maximumSize(const Hyprutils::Math::Vector2D& parent) {
    auto s = m_impl->data.size.calculate(parent);
    if (s.x != -1 && s.y != -1)
        return s;
    return std::nullopt;
}

bool CTextboxElement::acceptsMouseInput() {
    return true;
}

ePointerShape CTextboxElement::pointerShape() {
    return HT_POINTER_TEXT;
}

std::function<ePointerShape()> CTextboxElement::pointerShapeFn() {
    return [this] {
        if (m_impl->eyeBg && m_impl->lastCursorPos.x >= impl->position.w - STextboxImpl::EYE_W)
            return HT_POINTER_POINTER;
        return HT_POINTER_TEXT;
    };
}

bool CTextboxElement::acceptsKeyboardInput() {
    return true;
}

bool CTextboxElement::positioningDependsOnChild() {
    return m_impl->data.size.hasAuto();
}
