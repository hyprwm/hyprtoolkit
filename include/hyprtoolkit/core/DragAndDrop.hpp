#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/signal/Signal.hpp>

namespace Hyprtoolkit {
    // matches wl_data_device_manager.dnd_action, combine with bitwise or for masks
    enum eDndAction : uint8_t {
        HT_DND_ACTION_NONE = 0,
        HT_DND_ACTION_COPY = (1 << 0),
        HT_DND_ACTION_MOVE = (1 << 1),
        HT_DND_ACTION_ASK  = (1 << 2),
    };

    /*
        Something dragged over one of our windows.
        Keep it for as long as you read from it. Once the last ref is gone after a drop,
        the source is told the drop finished, e.g. so it can delete what was moved.
    */
    class IDragOffer {
      public:
        virtual ~IDragOffer() = default;

        virtual const std::vector<std::string>& mimeTypes() = 0;

        /* what the source allows, a mask of eDndAction */
        virtual uint32_t sourceActions() = 0;

        /* what the compositor picked from the source's actions and ours. Can change until the drop */
        virtual eDndAction action() = 0;

        /*
            Accept the drag with a mime type, or reject it with std::nullopt.
            Call it from the drag enter or motion handlers: the drop only reaches you if you accepted.
            Rejected again whenever the drag moves onto another element.
            Unless you call setActions(), accepting allows copying only.
        */
        virtual void accept(const std::optional<std::string>& mime) = 0;

        /*
            The actions you support, a mask of eDndAction, and the one you'd prefer, which has to be one of them.
            If action() is ask on the drop, call this with the one you chose for both before reading.
        */
        virtual void setActions(uint32_t supported, eDndAction preferred) = 0;

        /*
            Read the data for a mime type, usually after the drop. Doesn't block: the callback runs later,
            with std::nullopt if the data couldn't be read.
        */
        virtual void receive(const std::string& mime, std::function<void(std::optional<std::string>&&)>&& fn) = 0;

        struct {
            /* action() changed */
            Hyprutils::Signal::CSignalT<eDndAction> actionChanged;
        } m_events;

      protected:
        IDragOffer() = default;
    };

    struct SDragEvent {
        Hyprutils::Memory::CSharedPointer<IDragOffer> offer;

        /* relative to the element, or to the window for window events */
        Hyprutils::Math::Vector2D local;
    };
}
