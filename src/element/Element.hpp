#pragma once

#include <hyprtoolkit/element/Element.hpp>
#include <hyprtoolkit/core/DragAndDrop.hpp>
#include <hyprutils/signal/Signal.hpp>

#include <functional>

#include "../helpers/Memory.hpp"
#include "../core/Input.hpp"
#include "../core/AnimatedVariable.hpp"

#include <hyprutils/math/Box.hpp>

namespace Hyprtoolkit {
    class IToolkitWindow;
    struct SPositionerData;
    struct SToolkitWindowData;
    class CDynamicSize;

    struct SElementInternalData {
        Hyprutils::Memory::CWeakPointer<IElement>                self;
        Hyprutils::Memory::CWeakPointer<IToolkitWindow>          window;
        Hyprutils::Math::CBox                                    position;

        UP<SPositionerData>                                      positionerData;
        UP<SToolkitWindowData>                                   toolkitWindowData;

        std::vector<Hyprutils::Memory::CSharedPointer<IElement>> children;

        IElement::ePositionMode                                  positionMode  = IElement::HT_POSITION_AUTO;
        uint8_t                                                  positionFlags = 0;
        Hyprutils::Math::Vector2D                                absoluteOffset;
        bool                                                     growV                   = false;
        bool                                                     growH                   = false;
        float                                                    margin                  = 0;
        bool                                                     userRequestedMouseInput = false;
        bool                                                     alwaysMouseInput        = false;
        bool                                                     userRequestedTouchInput = false;
        bool                                                     userRequestedDrops      = false;
        std::optional<ePointerShape>                             userPointerShape;
        bool                                                     grouped          = false;
        bool                                                     overlay          = false;
        bool                                                     sizedByAbsolute  = false; // by absolute parts, like a button's label. Not others
        bool                                                     hasBeenPresented = false;
        bool                                                     visible          = true;

        float                                                    opacity          = 1.F;
        bool                                                     opacityAnimated  = false;
        bool                                                     geometryAnimated = false;
        PHLANIMVAR<float>                                        animatedOpacity;
        PHLANIMVAR<Hyprutils::Math::CBox>                        animatedGeometry;
        SP<Hyprutils::Animation::SAnimationPropertyConfig>       opacityAnimationConfig;
        SP<Hyprutils::Animation::SAnimationPropertyConfig>       geometryAnimationConfig;
        Hyprutils::Math::CBox                                    lastPresentationBounds;

        // tooltip
        std::string tooltip    = "";
        bool        hasTooltip = false;

        // rendering: clip children to parent box
        bool         clipChildren = false;

        WP<IElement> parent;

        bool         failedPositioning = false;

        struct {
            Hyprutils::Signal::CSignalT<Hyprutils::Math::Vector2D> mouseEnter; // local coords
            Hyprutils::Signal::CSignalT<Hyprutils::Math::Vector2D> mouseMove;  // local coords
            Hyprutils::Signal::CSignalT<Input::eMouseButton, bool> mouseButton;
            Hyprutils::Signal::CSignalT<Input::SMouseButtonEvent>  mouseButton2;
            Hyprutils::Signal::CSignalT<>                          mouseLeave;
            Hyprutils::Signal::CSignalT<Input::SAxisEvent>         mouseAxis;
            Hyprutils::Signal::CSignalT<Input::SKeyboardKeyEvent>  key;
            Hyprutils::Signal::CSignalT<Input::STouchEvent>        touchDown;
            Hyprutils::Signal::CSignalT<Input::STouchEvent>        touchMotion;
            Hyprutils::Signal::CSignalT<Input::STouchEvent>        touchUp;
            Hyprutils::Signal::CSignalT<Input::STouchEvent>        touchCancel;
            Hyprutils::Signal::CSignalT<>                          keyboardEnter;
            Hyprutils::Signal::CSignalT<>                          keyboardLeave;
            Hyprutils::Signal::CSignalT<SDragEvent>                dragEnter;
            Hyprutils::Signal::CSignalT<SDragEvent>                dragMotion;
            Hyprutils::Signal::CSignalT<>                          dragLeave;
            Hyprutils::Signal::CSignalT<SDragEvent>                drop;
        } m_externalEvents;

        struct {
            std::function<void(const Hyprutils::Math::Vector2D&)> mouseEnter;
            std::function<void()>                                 mouseLeave;
            std::function<void(const Hyprutils::Math::Vector2D&)> mouseMove;
            std::function<void(Input::eMouseButton, bool)>        mouseButton;
            std::function<void(const Input::SMouseButtonEvent&)>  mouseButton2;
            std::function<void(Input::eAxisAxis, float)>          mouseAxis;
            std::function<void(const Input::SAxisEvent&)>         mouseAxis2;
            std::function<void(const Input::STouchEvent&)>        touchDown;
            std::function<void(const Input::STouchEvent&)>        touchMotion;
            std::function<void(const Input::STouchEvent&)>        touchUp;
            std::function<void(const Input::STouchEvent&)>        touchCancel;
            std::function<void()>                                 repositioned;
            std::function<void(const SDragEvent&)>                dragEnter;
            std::function<void(const SDragEvent&)>                dragMotion;
            std::function<void()>                                 dragLeave;
            std::function<void(const SDragEvent&)>                drop;
        } userFns;

        //
        void                      bfHelper(std::vector<SP<IElement>> elements, const std::function<void(SP<IElement>)>& fn);
        void                      breadthfirst(const std::function<void(SP<IElement>)>& fn);
        void                      stackingOrder(const std::function<void(SP<IElement>)>& fn); // overlays last, what's drawn later is on top
        void                      setWindow(SP<IToolkitWindow> w);
        void                      attachChild(SP<IElement> child, size_t index);
        void                      adoptChildren(); // children added before self was set don't know their parent
        void                      damageEntire();
        void                      damagePresentation();
        void                      setPosition(const Hyprutils::Math::CBox& box);
        bool                      shown() const; // visible, and so are all the parents
        std::vector<SP<IElement>> visibleChildren() const;
        Hyprutils::Math::CBox     presentationBox(const Hyprutils::Math::CBox& box) const;
        Hyprutils::Math::CBox     presentationSubtreeBox() const;
        float                     effectiveOpacity() const;
        bool                      hasActiveGeometry() const;
        void                      setFailedPositioning(bool set);
        Hyprutils::Math::Vector2D maxChildSize(const Hyprutils::Math::Vector2D& parent, bool grow);
        Hyprutils::Math::Vector2D getPreferredSizeGeneric(const CDynamicSize& size, const Hyprutils::Math::Vector2D& parent, bool grow);
    };

}
