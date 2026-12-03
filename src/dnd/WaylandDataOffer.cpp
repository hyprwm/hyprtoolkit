#include "WaylandDataOffer.hpp"

using namespace Hyprtoolkit;

CWaylandDataOffer::CWaylandDataOffer(wl_proxy* offer) : m_offer(makeShared<CCWlDataOffer>(offer)) {
    m_offer->setOffer([this](CCWlDataOffer*, const char* mime) {
        if (mime)
            m_mimeTypes.emplace_back(mime);
    });
}
