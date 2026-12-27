#pragma once

#include <vector>
#include <cstdint>
#include <optional>
#include <functional>

#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/WeakPtr.hpp>
#include <hyprutils/memory/UniquePtr.hpp>
#include <hyprutils/math/Box.hpp>

#include "../types/PointerShape.hpp"
#include "../palette/Color.hpp"
#include "../core/Input.hpp"
#include "../core/Animation.hpp"
#include "../core/CoreMacros.hpp"

namespace Hyprtoolkit {

    struct SElementInternalData;
    struct SDragEvent;
    struct SDragSourceData;
    class IDragSource;

    using colorFn = std::function<CHyprColor()>;

    class IElement {
      public:
        enum ePositionMode : uint8_t {
            HT_POSITION_ABSOLUTE = 0,
            HT_POSITION_AUTO,
        };

        enum ePositionFlag : uint8_t {
            HT_POSITION_FLAG_HCENTER = (1 << 0),
            HT_POSITION_FLAG_VCENTER = (1 << 1),
            HT_POSITION_FLAG_CENTER  = HT_POSITION_FLAG_HCENTER | HT_POSITION_FLAG_VCENTER,
            HT_POSITION_FLAG_LEFT    = (1 << 2),
            HT_POSITION_FLAG_RIGHT   = (1 << 3),
            HT_POSITION_FLAG_TOP     = (1 << 4),
            HT_POSITION_FLAG_BOTTOM  = (1 << 5),

            HT_POSITION_FLAG_ALL = 0xFF,
        };

        virtual ~IElement();

        virtual void                      paint() = 0;
        virtual Hyprutils::Math::Vector2D size()  = 0;
        virtual Hyprutils::Math::Vector2D posFromParent();
        virtual void                      reposition(const Hyprutils::Math::CBox& box, const Hyprutils::Math::Vector2D& maxSize = {-1, -1});

        // TODO: move this to builders, this is clunky
        // An absolute element is placed by its flags, over what's there. It doesn't make its parent any bigger
        virtual void setPositionMode(ePositionMode mode);
        virtual void setPositionFlag(ePositionFlag flag, bool set);
        virtual void setAbsolutePosition(const Hyprutils::Math::Vector2D& offset);
        virtual void addChild(Hyprutils::Memory::CSharedPointer<IElement> child);
        // like addChild, but at an index. Moves the child there if it's already in. Past the end is the end
        virtual void insertChild(Hyprutils::Memory::CSharedPointer<IElement> child, size_t index);
        virtual void removeChild(Hyprutils::Memory::CSharedPointer<IElement> child);
        virtual void clearChildren();
        virtual void setMargin(float thick);

        // hidden elements, along with their children, take up no space, aren't drawn and get no input.
        // use setOpacity(0) to keep the space instead
        void         setVisible(bool visible);
        bool         visible() const;

        virtual void setGrouped(bool grouped);
        // drawn over everything else in the window, with what's in it, and it gets the mouse first too.
        // E.g. something shown over all of a window, dimming it. It's positioned as usual
        virtual void setOverlay(bool overlay);

        // this will make this element get mouse input, then you can get events
        virtual void setReceivesMouse(bool x);
        // with setReceivesMouse, it stays hovered while what's in it is, e.g. a row with buttons that show while it's hovered.
        // It gets enter and leave only for itself, and what's in it gets theirs too
        virtual void setAlwaysGetMouseInput(bool x);
        virtual void setMouseEnter(std::function<void(const Hyprutils::Math::Vector2D&)>&& fn);
        virtual void setMouseLeave(std::function<void()>&& fn);
        virtual void setMouseMove(std::function<void(const Hyprutils::Math::Vector2D&)>&& fn);
        virtual void setMouseButton(std::function<void(Input::eMouseButton, bool)>&& fn);
        // like setMouseButton, but with the position, the modifiers and the click count
        virtual void setMouseButton2(std::function<void(const Input::SMouseButtonEvent&)>&& fn);
        virtual void setMouseAxis(std::function<void(Input::eAxisAxis, float)>&& fn);
        // like setMouseAxis, but with the wheel steps and the source of the scroll
        virtual void setMouseAxis2(std::function<void(const Input::SAxisEvent&)>&& fn);
        // the cursor over this element, if it gets mouse input. std::nullopt goes back to the element's own
        void         setPointerShape(std::optional<ePointerShape> shape);
        virtual void setReceivesTouch(bool x);
        virtual void setTouchDown(std::function<void(const Input::STouchEvent&)>&& fn);
        virtual void setTouchMotion(std::function<void(const Input::STouchEvent&)>&& fn);
        virtual void setTouchUp(std::function<void(const Input::STouchEvent&)>&& fn);
        virtual void setTouchCancel(std::function<void(const Input::STouchEvent&)>&& fn);

        // this will make this element a drop target, then you get drag events while something is dragged over it.
        // accept the offer in the enter or motion handler to get the drop
        void setReceivesDrops(bool x);
        void setDragEnter(std::function<void(const SDragEvent&)>&& fn);
        void setDragMotion(std::function<void(const SDragEvent&)>&& fn);
        void setDragLeave(std::function<void()>&& fn);
        // the drag was dropped on this element. There's no leave after it
        void setDrop(std::function<void(const SDragEvent&)>&& fn);

        // start dragging something out of this element. Call it from a mouse or touch handler while the
        // button or finger is still down, e.g. once it moved far enough. Null if it couldn't start
        Hyprutils::Memory::CSharedPointer<IDragSource> startDrag(SDragSourceData&& data);

        // tooltips don't capture mouse input, parents keep receiving it
        virtual void setTooltip(std::string&&);

        virtual void setRepositioned(std::function<void()>&& fn);

        virtual void setGrow(bool grow);
        virtual void setGrow(bool growH, bool growV);

        // Installs a persistent policy. Future property/layout changes are animated.
        // Geometry is presentation-only; layout and input immediately use final coordinates.
        void animateOpacity(const SAnimation& animation);
        void animateGeometry(const SAnimation& animation);
        void setOpacity(float opacity);

        // re-evaluates the color functions of this element and everything in it, without a rebuild
        void refreshColors();

        // the size the element wants to be, without laying anything out. Works outside of a window, too.
        // an axis of maxSize that's 0 is unconstrained. Percentage sizes count as fitting the content
        Hyprutils::Math::Vector2D measure(const Hyprutils::Math::Vector2D& maxSize = {});

        // forces a reposition right now, useful for pre-calculating expected sizes
        virtual void forceReposition();

        HT_HIDDEN :

            /* Sizes for auto positioning in layouts */
            virtual std::optional<Hyprutils::Math::Vector2D>
                                                         preferredSize(const Hyprutils::Math::Vector2D& parent, bool grow = true);
        virtual std::optional<Hyprutils::Math::Vector2D> minimumSize(const Hyprutils::Math::Vector2D& parent);
        virtual std::optional<Hyprutils::Math::Vector2D> maximumSize(const Hyprutils::Math::Vector2D& parent);

        virtual bool                                     acceptsMouseInput();
        virtual bool                                     acceptsKeyboardInput();
        virtual bool                                     acceptsTouchInput();
        virtual ePointerShape                            pointerShape();
        virtual std::function<ePointerShape()>           pointerShapeFn();
        virtual bool                                     alwaysGetMouseInput();
        virtual void                                     imCommitNewText(const std::string& text);
        virtual void                                     imApplyText();

        virtual void                                     recheckColor();
        virtual bool                                     positioningDependsOnChild();
        virtual Hyprutils::Math::CBox                    opaqueBox();

        //

        Hyprutils::Memory::CUniquePointer<SElementInternalData> impl;

      protected:
        IElement();
    };
};
