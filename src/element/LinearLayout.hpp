#pragma once

#include "../helpers/Memory.hpp"
#include "../layout/Positioner.hpp"
#include "Element.hpp"

#include <hyprtoolkit/types/LayoutTypes.hpp>

#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/memory/Casts.hpp>

#include <algorithm>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace Hyprtoolkit::LinearLayout {
    struct SOptions {
        size_t         gap     = 0;
        eLayoutAlign   align   = HT_LAYOUT_ALIGN_CENTER;
        eLayoutJustify justify = HT_LAYOUT_JUSTIFY_START;
    };

    // the space children of a row / column share, i.e. what's left after the gaps between them.
    // Percent sizes are of this, so they add up without overflowing
    template <bool Horizontal>
    inline Hyprutils::Math::Vector2D withoutGaps(Hyprutils::Math::Vector2D space, size_t gap, size_t children) {
        const double GAPS = children > 1 ? Hyprutils::Memory::sc<double>(gap * (children - 1)) : 0.0;

        if constexpr (Horizontal)
            space.x = std::max(0.0, space.x - GAPS);
        else
            space.y = std::max(0.0, space.y - GAPS);

        return space;
    }

    // axis-agnostic reposition for row / column layouts. Horizontal=true means
    // children flow along x (row layout); false means they flow along y (column).
    // childSize must return the layout's preferred-or-minimum size for a child in the space given.
    // space is what the children share, see withoutGaps
    template <bool Horizontal>
    inline void reposition(IElement* self, const Hyprutils::Math::CBox& box, const std::vector<SP<IElement>>& C, const SOptions& options, const Hyprutils::Math::Vector2D& space,
                           const std::function<Hyprutils::Math::Vector2D(SP<IElement>, const Hyprutils::Math::Vector2D&)>& childSize) {
        using Vector2D = Hyprutils::Math::Vector2D;
        using CBox     = Hyprutils::Math::CBox;

        auto                axisPrimary = [](const Vector2D& v) -> double { return Horizontal ? v.x : v.y; };
        auto                boxPrimary  = [](const CBox& b) -> double { return Horizontal ? b.w : b.h; };
        auto                grows       = [](const SP<IElement>& e) -> bool { return Horizontal ? e->impl->growH : e->impl->growV; };

        const float         gap  = options.gap;
        const double        MAX  = (double)(uint64_t)boxPrimary(box); // floor to match upstream behavior
        double              used = 0;

        std::vector<size_t> sizes;
        sizes.resize(C.size());

        // what grows is sized in what the rest leave, like a row measures it. Otherwise text in it would
        // be as wide as all of the space, and not fit next to the rest
        std::vector<Vector2D> cSizes(C.size());
        double                fixed   = 0;
        size_t                growers = 0;
        for (size_t j = 0; j < C.size(); ++j) {
            if (grows(C.at(j))) {
                growers++;
                continue;
            }

            cSizes.at(j) = childSize(C.at(j), space);
            fixed += std::max(0.0, axisPrimary(cSizes.at(j)));
        }

        // what grows shares what's left
        Vector2D left = space;
        if constexpr (Horizontal)
            left.x = std::max(0.0, space.x - fixed) / std::max<size_t>(1, growers);
        else
            left.y = std::max(0.0, space.y - fixed) / std::max<size_t>(1, growers);

        for (size_t j = 0; j < C.size(); ++j) {
            if (grows(C.at(j)))
                cSizes.at(j) = childSize(C.at(j), left);
        }

        size_t i = 0;
        for (i = 0; i < C.size(); ++i) {
            const auto& child       = C.at(i);
            const float CURRENT_GAP = i == C.size() - 1 ? 0 : gap;

            Vector2D    cSize = cSizes.at(i);
            if (cSize == Vector2D{-1, -1})
                cSize = Horizontal ? Vector2D{1.F, box.h} : Vector2D{box.w, 1.F};

            if (used + axisPrimary(cSize) + CURRENT_GAP > MAX + 1) {
                // we exceeded our available space.
                if (!child->minimumSize(box.size())) {
                    // doesn't fit: disable
                    child->impl->setFailedPositioning(true);
                    continue;
                }

                cSize = *child->minimumSize(box.size());

                if (used + axisPrimary(cSize) + CURRENT_GAP > MAX + 1) {
                    // doesn't fit: try to shrink any previous element if it
                    // allows to do so. if we still can't fit after shrinking
                    // (needs > 0 below), the current child is dropped and we
                    // expand the previous one to cover the gap; minor visual
                    // artefact in degenerate cases but the layout stays sane.
                    float needs = (used + axisPrimary(cSize) + CURRENT_GAP) - (MAX + 1);
                    for (int j = (int)i - 1; j >= 0; --j) {
                        const auto& prevChild = C.at(j);
                        const auto  MIN       = prevChild->minimumSize(box.size());
                        if (!MIN.has_value()) {
                            // can shrink to zero. give all of it, continue if not enough.
                            if (needs > sizes.at(j)) {
                                needs -= sizes.at(j);
                                sizes.at(j) = 0;
                                continue;
                            }

                            sizes.at(j) -= needs;
                            needs = 0;
                            break;
                        } else if (axisPrimary(*MIN) < sizes.at(j)) {
                            // can shrink down to MIN. give all available slack, continue if not enough.
                            const double slack = sizes.at(j) - axisPrimary(*MIN);
                            if (needs > slack) {
                                sizes.at(j) -= slack;
                                needs -= slack;
                                continue;
                            }

                            sizes.at(j) -= needs;
                            needs = 0;
                            break;
                        }
                    }

                    if (needs > 0) {
                        // doesn't fit: disable and expand the last if possible
                        child->impl->setFailedPositioning(true);
                        if (i != 0) {
                            const auto& lastChild = C.at(i - 1);

                            if (lastChild->maximumSize(box.size()) && sizes.at(i - 1) + MAX - used > axisPrimary(*lastChild->maximumSize(box.size())))
                                continue; // too bad, we'll have a gap

                            sizes.at(i - 1) += MAX - used;
                        }
                        continue;
                    } else {
                        child->impl->setFailedPositioning(false);
                        sizes.at(i) = axisPrimary(cSize);

                        // recalc used, we changed prior sizes
                        used = 0;
                        for (const auto& s : sizes)
                            used += s + gap;

                        continue;
                    }
                }

                // squeeze the last element in
                child->impl->setFailedPositioning(false);
                sizes.at(i) = std::max(0.0, MAX - used); // used can be past MAX, we allow for one px
                used        = MAX;
                continue;
            }

            // can fit: use preferred
            sizes.at(i) = axisPrimary(cSize);
            child->impl->setFailedPositioning(false);
            used += axisPrimary(cSize) + CURRENT_GAP;
        }

        // what grows shares the remaining space evenly, the first gets what doesn't divide
        if (used < MAX && growers > 0) {
            const auto EXTRA = sc<size_t>(MAX - used);
            const auto EACH  = EXTRA / growers;
            auto       rest  = EXTRA - (EACH * growers);

            for (i = 0; i < C.size(); ++i) {
                if (!grows(C.at(i)))
                    continue;

                sizes.at(i) += EACH + rest;
                rest = 0;
            }

            used = MAX;
        }

        // sizes resolved: see where what's left goes
        double taken  = 0;
        size_t placed = 0;
        for (i = 0; i < C.size(); ++i) {
            if (C.at(i)->impl->failedPositioning)
                continue;

            taken += sizes.at(i) + (placed > 0 ? gap : 0);
            placed++;
        }

        const double LEFT   = std::max(0.0, MAX - taken);
        size_t       cursor = 0;
        double       spread = 0;

        switch (options.justify) {
            case HT_LAYOUT_JUSTIFY_START: break;
            case HT_LAYOUT_JUSTIFY_CENTER: cursor = LEFT / 2; break;
            case HT_LAYOUT_JUSTIFY_END: cursor = LEFT; break;
            case HT_LAYOUT_JUSTIFY_SPACE_BETWEEN: spread = placed > 1 ? LEFT / (placed - 1) : 0; break;
        }

        // and place each child
        const double CROSS = Horizontal ? box.h : box.w;
        for (i = 0; i < C.size(); ++i) {
            const auto& child = C.at(i);
            if (child->impl->failedPositioning)
                continue;

            const Vector2D cSize       = cSizes.at(i);
            const double   crossSize   = options.align == HT_LAYOUT_ALIGN_STRETCH ? CROSS : std::clamp(Horizontal ? cSize.y : cSize.x, 0.0, CROSS);
            double         crossOffset = 0;

            if (options.align == HT_LAYOUT_ALIGN_CENTER)
                crossOffset = (CROSS - crossSize) / 2;
            else if (options.align == HT_LAYOUT_ALIGN_END)
                crossOffset = CROSS - crossSize;

            CBox childBox;
            if constexpr (Horizontal) {
                childBox = CBox{box.x + (double)cursor, box.y + crossOffset, (double)sizes.at(i), crossSize};
                g_positioner->position(child, childBox, Vector2D{childBox.w + (MAX - used), box.h});
            } else {
                childBox = CBox{box.x + crossOffset, box.y + (double)cursor, crossSize, (double)sizes.at(i)};
                g_positioner->position(child, childBox, Vector2D{box.w, childBox.h + (MAX - used)});
            }

            cursor += (size_t)((Horizontal ? childBox.w : childBox.h) + gap + spread);
        }
    }
}
