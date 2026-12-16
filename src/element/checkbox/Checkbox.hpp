#pragma once

#include <hyprtoolkit/element/Checkbox.hpp>
#include <hyprtoolkit/element/Rectangle.hpp>
#include <hyprtoolkit/element/RowLayout.hpp>
#include <hyprtoolkit/element/Text.hpp>
#include <hyprtoolkit/element/Null.hpp>

#include "../../helpers/Memory.hpp"
#include "../../core/AnimatedVariable.hpp"

namespace Hyprtoolkit {
    struct SCheckmarkData {
        CDynamicSize size  = {CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}};
        colorFn      color = [] { return CHyprColor{1.F, 0.F, 0.F}; };
    };

    class CCheckmarkElement : public IElement {
      public:
        static Hyprutils::Memory::CSharedPointer<CCheckmarkElement> create(const SCheckmarkData& data);
        virtual ~CCheckmarkElement() = default;

      private:
        CCheckmarkElement(const SCheckmarkData& data);

        virtual void                                     paint();
        virtual void                                     recheckColor();
        virtual void                                     reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual Hyprutils::Math::Vector2D                size();
        virtual std::optional<Hyprutils::Math::Vector2D> preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D> minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual std::optional<Hyprutils::Math::Vector2D> maximumSize(const Hyprutils::Math::Vector2D& parent);

        SCheckmarkData                                   m_data;

        PHLANIMVAR<CHyprColor>                           m_color;

        friend class CCheckboxElement;
    };

    struct SCheckboxData {
        std::string                                                                    label;
        bool                                                                           markup  = true;
        bool                                                                           toggled = false;
        eCheckboxStyle                                                                 style   = HT_CHECKBOX_STYLE_CHECKMARK;
        std::function<void(Hyprutils::Memory::CSharedPointer<CCheckboxElement>, bool)> onToggled;
        CDynamicSize                                                                   size{CDynamicSize::HT_SIZE_AUTO, CDynamicSize::HT_SIZE_AUTO, {}};

        // false: only shows a state, clicks go to what's under it
        bool interactable = true;
    };

    struct SCheckboxImpl {
        SCheckboxData                                   data;

        std::function<void(SP<CCheckboxElement>, bool)> onToggledInternal;

        WP<CCheckboxElement>                            self;
        SP<CRectangleElement>                           background;
        SP<IElement>                                    foreground;

        // only present with a label
        SP<CRowLayoutElement> layout;
        SP<CTextElement>      label;

        bool                  primedForUp = false;
    };
}
