#pragma once

#include "Element.hpp"
#include "../types/SizeType.hpp"

namespace Hyprtoolkit {
    struct SScrollAreaData;
    struct SScrollAreaImpl;
    class CScrollAreaElement;

    class CScrollAreaBuilder {
      public:
        ~CScrollAreaBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder>        scrollX(bool);
        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder>        scrollY(bool);
        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder>        blockUserScroll(bool);
        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder>        showScrollbar(bool);
        // the scroll changed, whether the user, setScroll() or a layout did it
        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder>
        onScrolled(std::function<void(Hyprutils::Memory::CSharedPointer<CScrollAreaElement>, const Hyprutils::Math::Vector2D&)>&&);
        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder>        size(CDynamicSize&&);

        Hyprutils::Memory::CSharedPointer<CScrollAreaElement>        commence();

      private:
        Hyprutils::Memory::CWeakPointer<CScrollAreaBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SScrollAreaData>  m_data;
        Hyprutils::Memory::CWeakPointer<CScrollAreaElement> m_element;

        CScrollAreaBuilder() = default;

        friend class CScrollAreaElement;
    };

    class CScrollAreaElement : public IElement {
      public:
        virtual ~CScrollAreaElement() = default;

        Hyprutils::Memory::CSharedPointer<CScrollAreaBuilder> rebuild();
        virtual Hyprutils::Math::Vector2D                     size();

        // where it's going to be, if it's still on its way there
        Hyprutils::Math::Vector2D                             getCurrentScroll();
        // as of the last layout
        Hyprutils::Math::Vector2D                             getMaxScroll();
        // immediate, not animated
        void                                                  setScroll(const Hyprutils::Math::Vector2D&);

        // how the wheel and ensureVisible() scroll, AnimationPresets::Fast unless set. Touchpads and the scrollbar are always immediate.
        // users can turn it off for everything in their config
        void animateScroll(const SAnimation& animation);

        // scrolls just enough to show an element in here, or a box in content coordinates.
        // done on the next layout, so they don't have to be laid out yet.
        void ensureVisible(Hyprutils::Memory::CSharedPointer<IElement> element);
        void ensureVisible(const Hyprutils::Math::CBox& box);

        // user children are routed into the inner scrolled layer
        virtual void addChild(Hyprutils::Memory::CSharedPointer<IElement> child);
        virtual void insertChild(Hyprutils::Memory::CSharedPointer<IElement> child, size_t index);
        virtual void removeChild(Hyprutils::Memory::CSharedPointer<IElement> child);
        virtual void clearChildren();

      private:
        CScrollAreaElement(const SScrollAreaData& data);
        static Hyprutils::Memory::CSharedPointer<CScrollAreaElement> create(const SScrollAreaData& data);

        void                                                         init();
        void                                                         replaceData(const SScrollAreaData& data);

        // builds or tears down the scrollbar elements to match showScrollbar
        void rebuildScrollbars();
        // sizes, places and shows/hides the scrollbars for the current scroll state
        void                                                         layoutScrollbars();

        virtual void                                                 paint();
        virtual void                                                 reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual std::optional<Hyprutils::Math::Vector2D>             preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D>             minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual bool                                                 acceptsMouseInput();
        virtual bool                                                 alwaysGetMouseInput();
        virtual ePointerShape                                        pointerShape();
        virtual bool                                                 positioningDependsOnChild();

        Hyprutils::Memory::CUniquePointer<SScrollAreaImpl>           m_impl;

        friend class CScrollAreaBuilder;
    };
};
