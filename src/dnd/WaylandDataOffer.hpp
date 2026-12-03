#pragma once

#include <string>
#include <vector>

#include <wayland.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    // a wl_data_offer, for the selection or for a drag
    class CWaylandDataOffer {
      public:
        CWaylandDataOffer(wl_proxy* offer);
        ~CWaylandDataOffer() = default;

        SP<CCWlDataOffer>        m_offer;
        std::vector<std::string> m_mimeTypes;
    };
}
