#pragma once

#include "Element.hpp"
#include "../types/SizeType.hpp"
#include "../types/FontTypes.hpp"

#include <hyprutils/memory/UniquePtr.hpp>
#include <tuple>

namespace Hyprtoolkit {

    struct STextboxImpl;
    struct STextboxData;
    class CTextboxElement;

    class CTextboxBuilder {
      public:
        ~CTextboxBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CTextboxBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        placeholder(std::string&&);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        defaultText(std::string&&);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        onTextEdited(std::function<void(Hyprutils::Memory::CSharedPointer<CTextboxElement>, const std::string&)>&&);
        // Enter in a single-line textbox, or a multiline one that submits on it
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        onSubmit(std::function<void(Hyprutils::Memory::CSharedPointer<CTextboxElement>, const std::string&)>&&);
        // Ctrl+V, with the types of what's in the clipboard. Return true if you handled it, e.g. pasted an image, and the textbox won't paste text
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        onPaste(std::function<bool(Hyprutils::Memory::CSharedPointer<CTextboxElement>, const std::vector<std::string>&)>&&);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        onFocusChanged(std::function<void(Hyprutils::Memory::CSharedPointer<CTextboxElement>, bool)>&&);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        multiline(bool);
        // in a multiline textbox, Enter submits and Shift+Enter makes a new line, like in a chat
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        submitOnEnter(bool);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        password(bool);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        eyeIcon(bool);
        // of the text and the placeholder
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        fontSize(CFontSize&&);
        Hyprutils::Memory::CSharedPointer<CTextboxBuilder>        size(CDynamicSize&&);

        Hyprutils::Memory::CSharedPointer<CTextboxElement>        commence();

      private:
        Hyprutils::Memory::CWeakPointer<CTextboxBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<STextboxData>  m_data;
        Hyprutils::Memory::CWeakPointer<CTextboxElement> m_element;

        CTextboxBuilder() = default;

        friend class CTextboxElement;
    };

    class CTextboxElement : public IElement {
      public:
        virtual ~CTextboxElement() = default;

        Hyprutils::Memory::CSharedPointer<CTextboxBuilder> rebuild();
        virtual Hyprutils::Math::Vector2D                  size();
        void                                               focus(bool focus = true);
        // whether this textbox has its window's keyboard focus
        bool                                               focused() const;
        std::string_view                                   currentText();
        size_t                                             cursorPos() const;
        std::tuple<ssize_t, ssize_t>                       selection() const;
        // in bytes, like cursorPos(). The cursor goes to the end, an empty selection only moves it
        void                                               setSelection(size_t begin, size_t end);
        void                                               selectAll();
        void                                               setText(std::string text);
        // like typing and backspace, at the cursor or over the selection. These don't call onTextEdited
        void                                               insertText(const std::string& text);
        void                                               eraseBackwards();
        void                                               setPassword(bool password);

      private:
        static Hyprutils::Memory::CSharedPointer<CTextboxElement> create(const STextboxData& data);
        CTextboxElement(const STextboxData& data);

        void                                             replaceData(const STextboxData& data);
        void                                             init();

        virtual void                                     paint();
        virtual void                                     reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual std::optional<Hyprutils::Math::Vector2D> preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D> minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual std::optional<Hyprutils::Math::Vector2D> maximumSize(const Hyprutils::Math::Vector2D& parent);
        virtual bool                                     acceptsMouseInput();
        virtual ePointerShape                            pointerShape();
        virtual std::function<ePointerShape()>           pointerShapeFn();
        virtual bool                                     acceptsKeyboardInput();
        virtual void                                     imCommitNewText(const std::string&);
        virtual void                                     imApplyText();
        virtual bool                                     positioningDependsOnChild();

        Hyprutils::Memory::CUniquePointer<STextboxImpl>  m_impl;

        friend class CTextboxBuilder;
    };
};
