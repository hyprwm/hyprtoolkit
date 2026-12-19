#pragma once

#include "Element.hpp"
#include "../types/SizeType.hpp"
#include "../types/LayoutTypes.hpp"

namespace Hyprtoolkit {
    struct SRowLayoutData;
    struct SRowLayoutImpl;
    class CRowLayoutElement;

    class CRowLayoutBuilder {
      public:
        ~CRowLayoutBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CRowLayoutBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CRowLayoutBuilder>        gap(size_t gap);
        // HT_LAYOUT_ALIGN_CENTER by default
        Hyprutils::Memory::CSharedPointer<CRowLayoutBuilder> align(eLayoutAlign);
        // HT_LAYOUT_JUSTIFY_START by default
        Hyprutils::Memory::CSharedPointer<CRowLayoutBuilder> justify(eLayoutJustify);
        Hyprutils::Memory::CSharedPointer<CRowLayoutBuilder> size(CDynamicSize&&);

        Hyprutils::Memory::CSharedPointer<CRowLayoutElement> commence();

      private:
        Hyprutils::Memory::CWeakPointer<CRowLayoutBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SRowLayoutData>  m_data;
        Hyprutils::Memory::CWeakPointer<CRowLayoutElement> m_element;

        CRowLayoutBuilder() = default;

        friend class CRowLayoutElement;
    };

    class CRowLayoutElement : public IElement {
      public:
        virtual ~CRowLayoutElement() = default;

        Hyprutils::Memory::CSharedPointer<CRowLayoutBuilder> rebuild();
        virtual Hyprutils::Math::Vector2D                    size();

      private:
        CRowLayoutElement(const SRowLayoutData& data);
        static Hyprutils::Memory::CSharedPointer<CRowLayoutElement> create(const SRowLayoutData& data);

        void                                                        replaceData(const SRowLayoutData& data);

        virtual void                                                paint();
        virtual void                                                reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual std::optional<Hyprutils::Math::Vector2D>            preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D>            minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual bool                                                positioningDependsOnChild();
        Hyprutils::Math::Vector2D                                   childSize(Hyprutils::Memory::CSharedPointer<IElement> child, const Hyprutils::Math::Vector2D& space);

        Hyprutils::Memory::CUniquePointer<SRowLayoutImpl>           m_impl;

        friend class CCheckboxElement;
        friend class CSpinboxElement;
        friend class CSpinboxSpinner;
        friend class CRowLayoutBuilder;
        friend class CSliderSlider;
        friend class CSliderElement;
        friend class CComboboxElement;
        friend class CComboboxClickable;
    };
};
