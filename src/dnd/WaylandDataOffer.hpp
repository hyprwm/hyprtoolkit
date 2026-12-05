#pragma once

#include <string>
#include <vector>

#include <hyprtoolkit/core/DragAndDrop.hpp>

#include <wayland.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    // a wl_data_offer, for the selection or for a drag
    class CWaylandDataOffer : public IDragOffer {
      public:
        static SP<CWaylandDataOffer> create(wl_proxy* offer);
        ~CWaylandDataOffer() override;

        const std::vector<std::string>& mimeTypes() override;
        uint32_t                        sourceActions() override;
        eDndAction                      action() override;
        void                            accept(const std::optional<std::string>& mime) override;
        void                            setActions(uint32_t supported, eDndAction preferred) override;
        void                            receive(const std::string& mime, std::function<void(std::optional<std::string>&&)>&& fn) override;

        // the display is going away
        void                     releaseWayland();

        SP<CCWlDataOffer>        m_offer;
        WP<CWaylandDataOffer>    m_self;
        std::vector<std::string> m_mimeTypes;

        // set once it enters a surface, selection offers stay as they are
        std::optional<uint32_t> m_enterSerial;
        bool                    m_dropped = false;

      private:
        CWaylandDataOffer(wl_proxy* offer);

        // actions are v3
        bool                       hasActions() const;

        uint32_t                   m_sourceActions    = HT_DND_ACTION_NONE;
        uint32_t                   m_supportedActions = HT_DND_ACTION_NONE;
        eDndAction                 m_action           = HT_DND_ACTION_NONE;
        std::optional<std::string> m_acceptedMime;
    };
}
