#pragma once

#include <hyprtoolkit/core/DragAndDrop.hpp>

#include <wayland.hpp>

#include "../helpers/Memory.hpp"

namespace Hyprtoolkit {
    class CWaylandDragSource : public IDragSource {
      public:
        static SP<CWaylandDragSource> create(SP<CCWlDataSource> source, SDragSourceData&& data);
        ~CWaylandDragSource() override = default;

        void cancel() override;

        // whether an offer has exactly what we offered
        bool                   offers(const std::vector<std::string>& mimeTypes) const;

        SP<CCWlSurface>        createIcon();

        void                   releaseWayland();

        SP<CCWlDataSource>     m_source;
        SP<CCWlSurface>        m_iconSurface;
        SP<CCWlBuffer>         m_iconBuffer;
        SDragSourceData        m_data;
        WP<CWaylandDragSource> m_self;

      private:
        CWaylandDragSource(SP<CCWlDataSource> source, SDragSourceData&& data);

        // the platform lets go of us
        void       end();

        eDndAction m_action = HT_DND_ACTION_NONE;
    };
}
