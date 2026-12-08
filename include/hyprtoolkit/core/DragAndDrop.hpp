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

    struct SDragIcon {
        std::vector<uint8_t>      pixels;
        Hyprutils::Math::Vector2D size;
        Hyprutils::Math::Vector2D hotspot;
    };

    struct SDragSourceData {
        /* what the data can be given as, at least one */
        std::vector<std::string> mimeTypes;

        /* a mask of eDndAction, at least one */
        uint32_t actions = HT_DND_ACTION_COPY;

        /* gives the data as one of mimeTypes, whenever a target asks for it */
        std::function<std::string(const std::string& mime)> provider;

        std::optional<SDragIcon>                            icon;
    };

    /*
        A drag we started. The toolkit keeps it until it ends, you only need to keep it to cancel it.
    */
    class IDragSource {
      public:
        virtual ~IDragSource() = default;

        /* stop the drag. Nothing is emitted after this */
        virtual void cancel() = 0;

        struct {
            /* the mime type whatever is under the drag accepted, or std::nullopt if nothing did */
            Hyprutils::Signal::CSignalT<std::optional<std::string>> targetChanged;

            /* the action the compositor picked */
            Hyprutils::Signal::CSignalT<eDndAction> actionChanged;

            /* dropped on something that accepted it, which might still be reading the data */
            Hyprutils::Signal::CSignalT<> dropPerformed;

            /* the target is done, with the final action. If it's a move, delete what was dragged */
            Hyprutils::Signal::CSignalT<eDndAction> finished;

            /* the drag ended without anything happening */
            Hyprutils::Signal::CSignalT<> cancelled;
        } m_events;

      protected:
        IDragSource() = default;
    };

    /*
        The local paths in a text/uri-list, e.g. files dropped from a file manager. Percent-decoded.
        Skips comments, and anything that isn't a file on this machine or isn't a valid uri.
    */
    std::vector<std::string> filePathsFromUriList(const std::string& list);
}
