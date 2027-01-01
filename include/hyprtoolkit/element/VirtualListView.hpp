#pragma once

#include "Element.hpp"
#include "../types/SizeType.hpp"

#include <hyprutils/memory/UniquePtr.hpp>

namespace Hyprtoolkit {

    struct SVirtualListViewData;
    struct SVirtualListViewImpl;
    class CVirtualListViewElement;

    /*
        A vertical list that only has elements for the items around what's shown, so it stays fast with
        any amount of them. Items are made by the factory when they scroll into view, and dropped once
        they're far enough out of it. Items can be any height, they're measured once they're made.

        Tell it about changes to the items with insertItems(), removeItems() and so on: what's on screen
        doesn't move when items change above it.
    */
    class CVirtualListViewBuilder {
      public:
        ~CVirtualListViewBuilder() = default;

        static Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder> begin();
        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder>        itemCount(size_t);
        // makes the element for the item at an index. Called whenever it scrolls into view, not just once
        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder> itemFactory(std::function<Hyprutils::Memory::CSharedPointer<IElement>(size_t index)>&&);
        // how tall an item is until it's measured. The closer, the fewer items are made and dropped while it's found out
        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder> estimatedItemHeight(float);
        // like a chat: starts at the end and follows new items there, until scrolled away from it.
        // Items that don't fill the list sit at its bottom
        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder> anchorToEnd(bool);
        // the items that are visible changed, first and last inclusive. Not with items that are only around for scrolling
        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder>
        onVisibleRangeChanged(std::function<void(Hyprutils::Memory::CSharedPointer<CVirtualListViewElement>, size_t first, size_t last)>&&);
        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder> size(CDynamicSize&&);

        Hyprutils::Memory::CSharedPointer<CVirtualListViewElement> commence();

      private:
        Hyprutils::Memory::CWeakPointer<CVirtualListViewBuilder> m_self;
        Hyprutils::Memory::CUniquePointer<SVirtualListViewData>  m_data;
        Hyprutils::Memory::CWeakPointer<CVirtualListViewElement> m_element;

        CVirtualListViewBuilder() = default;

        friend class CVirtualListViewElement;
    };

    class CVirtualListViewElement : public IElement {
      public:
        virtual ~CVirtualListViewElement() = default;

        Hyprutils::Memory::CSharedPointer<CVirtualListViewBuilder> rebuild();
        virtual Hyprutils::Math::Vector2D                          size();

        size_t                                                     itemCount() const;

        // count new items at index, past the end is the end
        void insertItems(size_t index, size_t count);
        void removeItems(size_t index, size_t count);
        // items that changed get made by the factory again
        void updateItems(size_t index, size_t count = 1);
        // all of the items are new
        void reset(size_t count);

        // puts the item at the top, as far as it can go
        void scrollToIndex(size_t index);
        // and stays there while items are added, until scrolled away
        void scrollToEnd();

        // how the wheel scrolls, AnimationPresets::Fast unless set. Touchpads and the above are always immediate.
        // users can turn it off for everything in their config
        void animateScroll(const SAnimation& animation);

        // children come from the factory
        virtual void addChild(Hyprutils::Memory::CSharedPointer<IElement> child);
        virtual void insertChild(Hyprutils::Memory::CSharedPointer<IElement> child, size_t index);
        virtual void removeChild(Hyprutils::Memory::CSharedPointer<IElement> child);
        virtual void clearChildren();

      private:
        CVirtualListViewElement(const SVirtualListViewData& data);
        static Hyprutils::Memory::CSharedPointer<CVirtualListViewElement> create(const SVirtualListViewData& data);

        void                                                              replaceData(const SVirtualListViewData& data);

        virtual void                                                      paint();
        virtual void                                                      reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});
        virtual std::optional<Hyprutils::Math::Vector2D>                  preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D>                  minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual bool                                                      acceptsMouseInput();
        virtual bool                                                      alwaysGetMouseInput();
        virtual ePointerShape                                             pointerShape();
        virtual bool                                                      positioningDependsOnChild();

        Hyprutils::Memory::CUniquePointer<SVirtualListViewImpl>           m_impl;

        friend class CVirtualListViewBuilder;
        friend struct SVirtualListViewImpl;
    };
};
