#include <hyprtoolkit/element/VirtualListView.hpp>

#include "../../helpers/Memory.hpp"
#include "../../helpers/Signal.hpp"

#include <optional>
#include <utility>
#include <vector>

namespace Hyprtoolkit {
    class CSmoothScroll;

    struct SVirtualListViewData {
        CDynamicSize                                                     size                = CDynamicSize(CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1});
        size_t                                                           itemCount           = 0;
        float                                                            estimatedItemHeight = 32.F;
        bool                                                             anchorToEnd         = false;
        std::function<SP<IElement>(size_t index)>                        itemFactory;
        std::function<void(SP<CVirtualListViewElement>, size_t, size_t)> onVisibleRangeChanged;
    };

    struct SVirtualListItem {
        size_t       index = 0;
        SP<IElement> element;
        // the layout it was last measured in
        size_t measuredIn = 0;
    };

    struct SVirtualListViewImpl {
        SVirtualListViewData        data;

        WP<CVirtualListViewElement> self;

        // of every item, estimated until it's made and measured. Mark the offsets dirty when they change
        std::vector<float> heights;

        // offsets.at(i) is the top of item i, the last one is the end of all of them
        std::vector<double> offsets;
        bool                offsetsDirty = true;
        void                ensureOffsets();

        // the ones that have an element, by index
        std::vector<SVirtualListItem> items;
        // dropped, kept until the next layout made what replaces them. Those can then take what's cached
        // for them, e.g. images, instead of loading it again
        std::vector<SP<IElement>> retired;

        // where the view is: its top is anchorDelta below the top of the anchor item. Not in pixels from the
        // top, so items changing above don't move what's shown. Anchored to the end, it's the view's bottom
        // instead, like a chat: what's read stays when older items come in anywhere above it
        size_t anchorIndex = 0;
        double anchorDelta = 0;
        // where the anchor item's top is from the view's
        double anchorTop(double viewHeight) const;

        // following the end as items are added
        bool              pinnedToEnd = false;

        UP<CSmoothScroll> smooth;
        // it's scrolling to the end and follows it from there, even if that moved in the meantime
        bool headedToEnd = false;

        // asked to be at the top, until the next layout measured what's around it
        std::optional<size_t>                    scrollTarget;

        std::optional<std::pair<size_t, size_t>> notifiedRange;

        // from the top of the first item. Item count is the end of the last
        double offsetOf(size_t index);
        double total();
        // the item at an offset from the top, clamped to the ones there are
        size_t indexAt(double offset);

        double maxScroll();
        double currentScroll();
        // where the view is, in pixels from the top. A user scroll, so it might pin or unpin the end
        void setScroll(double scroll);

        void anchorAt(double scroll);

        // counts layouts, so items are measured once in each
        size_t layoutGeneration = 0;

        // makes the element for an item if it has none and measures it. Whether it's a different height than thought
        bool ensureItem(size_t index, double width);
        // makes and measures what's around the view, out from the anchor, and drops the rest. Whether anything was a different height than thought
        bool fill(const Hyprutils::Math::CBox& box);
        void layout();

        void dropItems(size_t first, size_t count);
        void scheduleLayout();
        void notifyVisibleRange();

        struct {
            CHyprSignalListener axis;
            CHyprSignalListener button;
        } listeners;
    };
}
