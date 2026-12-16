#pragma once

#include "IWaylandWindow.hpp"

namespace Hyprtoolkit {

    class CWaylandWindow;

    // TODO: de-dup this shit
    class CWaylandPopup : public IWaylandWindow {
      public:
        CWaylandPopup(const SWindowCreationData& data, SP<IWaylandWindow> parent);
        virtual ~CWaylandPopup();

        virtual void close();
        virtual void open();

        virtual void mouseButton(const Input::eMouseButton button, bool state);

      protected:
        // unlike other windows, a popup keeps working with its own popups open, e.g. a menu with a submenu
        virtual bool blockedByPopups() const;

      private:
        void                closePopups();

        WP<IWaylandWindow>  m_parent;
        SWindowCreationData m_creationData;

        struct {
            SP<CCXdgPositioner> xdgPositioner;
            SP<CCXdgPopup>      xdgPopup;
            bool                grabbed = false;
        } m_wlPopupState;

        friend class CWaylandPlatform;
        friend class CWaylandWindow;
    };
};
