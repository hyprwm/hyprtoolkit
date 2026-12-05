#pragma once

#include "wayland.hpp"
#include "xdg-output-unstable-v1.hpp"

#include <cstdint>
#include <hyprtoolkit/core/Output.hpp>

#include <hyprutils/math/Misc.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/WeakPtr.hpp>
#include <hyprutils/math/Vector2D.hpp>

namespace Hyprtoolkit {
    class CWaylandOutput : public IOutput {
      public:
        CWaylandOutput(wl_proxy* wlResource, uint32_t id);
        ~CWaylandOutput() = default;

        virtual uint32_t                                  handle();
        virtual std::string                               port();
        virtual std::string                               desc();
        virtual uint32_t                                  fps();
        virtual Hyprutils::Math::Vector2D                 pixelSize();
        virtual Hyprutils::Math::CBox                     logicalBox();

        void                                              initXdgOutput(Hyprutils::Memory::CSharedPointer<CCZxdgOutputManagerV1> manager);

        uint32_t                                          m_id        = 0;
        bool                                              m_focused   = false;
        Hyprutils::Memory::CSharedPointer<CCWlOutput>     m_wlOutput  = nullptr;
        Hyprutils::Memory::CSharedPointer<CCZxdgOutputV1> m_xdgOutput = nullptr;

        struct {
            bool                        done      = false;
            Hyprutils::Math::eTransform transform = Hyprutils::Math::HYPRUTILS_TRANSFORM_NORMAL;
            Hyprutils::Math::Vector2D   size; // not rotated
            Hyprutils::Math::CBox       logicalBox;
            uint32_t                    fps   = 60;
            uint32_t                    scale = 1;
            std::string                 name  = "";
            std::string                 port  = "";
            std::string                 desc  = "";
        } m_configuration;
    };
}
