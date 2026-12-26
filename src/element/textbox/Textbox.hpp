#pragma once

#include <hyprtoolkit/element/Textbox.hpp>
#include <hyprutils/signal/Listener.hpp>

#include "../../helpers/Memory.hpp"

using namespace Hyprutils::Signal;

namespace Hyprtoolkit {

    class CRectangleElement;
    class CNullElement;
    class CTextElement;

    struct STextboxData {
        std::string                                                                                 text;
        std::string                                                                                 placeholder;
        std::function<void(Hyprutils::Memory::CSharedPointer<CTextboxElement>, const std::string&)> onTextEdited;
        std::function<void(Hyprutils::Memory::CSharedPointer<CTextboxElement>, const std::string&)> onSubmit;
        std::function<void(Hyprutils::Memory::CSharedPointer<CTextboxElement>, bool)>               onFocusChanged;
        std::function<bool(Hyprutils::Memory::CSharedPointer<CTextboxElement>, const std::vector<std::string>&)> onPaste;
        bool                                                                                        multiline     = true;
        bool                                                                                        submitOnEnter = false;
        bool                                                                                        password      = false;
        bool                                                                                        eyeIcon       = false;
        CFontSize                                                                                   fontSize{CFontSize::HT_FONT_TEXT};
        CDynamicSize                                                                                size{CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}};
    };
    struct STextboxImpl {
        STextboxData                       data;

        WP<CTextboxElement>                self;

        SP<CRectangleElement>              bg;
        SP<CNullElement>                   bgInnerCont;
        SP<CNullElement>                   cursorCont;
        SP<CRectangleElement>              cursor;
        SP<CNullElement>                   selectBgCont;
        std::vector<SP<CRectangleElement>> selectBgs;
        SP<CTextElement>                   text;
        SP<CTextElement>                   placeholder;
        SP<CRectangleElement>              eyeBg;
        SP<CTextElement>                   eyeText;

        static constexpr float             EYE_W = 28.F;

        bool                               active            = false;
        bool                               firstAttachedPass = false;
        bool                               eyeHover          = false;

        struct {
            CHyprSignalListener key;
            CHyprSignalListener enter;
            CHyprSignalListener leave;
            CHyprSignalListener mouseMove;
            CHyprSignalListener mouseButton;
            CHyprSignalListener mouseLeave;
        } listeners;

        struct {
            size_t      cursor = 0;
            std::string imText;
            ssize_t     selectBegin = -1, selectEnd = -1;
        } inputState;

        void                      notifyFocus(bool focused);
        void                      clearSelect();
        void                      updateSelect();
        void                      updateEyeIcon();
        void                      updateEyeSymbol();
        bool                      hasSelect() const;
        void                      removeSelectedText();
        void                      paste(std::string text);
        void                      focusCursorAtClickedChar();
        size_t                    moveLineBackwards() const;
        size_t                    moveLineForwards() const;
        size_t                    moveWordBackwards() const;
        size_t                    moveWordForwards() const;
        size_t                    clampToChar(size_t byte) const;
        size_t                    moveCharBackwards() const;
        size_t                    moveCharForwards() const;
        void                      updateLabel(bool textEdited = false);
        void                      updateCursor();
        size_t                    srcToDisplay(size_t srcByte) const;
        size_t                    displayToSrc(size_t displayByte) const;

        Hyprutils::Math::Vector2D lastCursorPos;
    };
}
