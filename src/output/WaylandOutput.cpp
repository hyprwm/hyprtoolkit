#include "WaylandOutput.hpp"
#include "../core/InternalBackend.hpp"
#include "../helpers/Memory.hpp"

#include <cmath>

using namespace Hyprtoolkit;

static Hyprutils::Math::eTransform wlTransformToHyprutils(wl_output_transform t) {
    switch (t) {
        case WL_OUTPUT_TRANSFORM_NORMAL: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_NORMAL;
        case WL_OUTPUT_TRANSFORM_180: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_180;
        case WL_OUTPUT_TRANSFORM_90: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_90;
        case WL_OUTPUT_TRANSFORM_270: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_270;
        case WL_OUTPUT_TRANSFORM_FLIPPED: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_FLIPPED;
        case WL_OUTPUT_TRANSFORM_FLIPPED_180: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_FLIPPED_180;
        case WL_OUTPUT_TRANSFORM_FLIPPED_270: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_FLIPPED_270;
        case WL_OUTPUT_TRANSFORM_FLIPPED_90: return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_FLIPPED_90;
        default: break;
    }
    return Hyprutils::Math::eTransform::HYPRUTILS_TRANSFORM_NORMAL;
}

CWaylandOutput::CWaylandOutput(wl_proxy* wlResource, uint32_t id) : m_id(id), m_wlOutput(makeShared<CCWlOutput>(wlResource)) {
    m_wlOutput->setDescription([this](CCWlOutput* r, const char* description) {
        m_configuration.desc = description ? std::string{description} : "";
        g_logger->log(HT_LOG_DEBUG, "wayland output {}: description {}", m_id, m_configuration.desc);
    });

    m_wlOutput->setName([this](CCWlOutput* r, const char* name) {
        m_configuration.name = std::string{name} + m_configuration.name;
        m_configuration.port = std::string{name};
        g_logger->log(HT_LOG_DEBUG, "wayland output {}: name {}", m_id, name);
    });

    m_wlOutput->setScale([this](CCWlOutput* r, int32_t sc) { m_configuration.scale = sc; });

    m_wlOutput->setDone([this](CCWlOutput* r) {
        m_configuration.done = true;
        g_logger->log(HT_LOG_DEBUG, "wayland output {}: done", m_id);
    });

    m_wlOutput->setMode([this](CCWlOutput* r, uint32_t flags, int32_t width, int32_t height, int32_t refresh) {
        m_configuration.size = {width, height};

        // in mHz, 0 when it makes no sense for the output
        if (refresh > 0)
            m_configuration.fps = std::round(refresh / 1000.0);

        g_logger->log(HT_LOG_DEBUG, "wayland output {}: dimensions {} @ {}", m_id, m_configuration.size, m_configuration.fps);
    });

    m_wlOutput->setGeometry(
        [this](CCWlOutput* r, int32_t x, int32_t y, int32_t physical_width, int32_t physical_height, int32_t subpixel, const char* make, const char* model, int32_t transform_) {
            m_configuration.transform = wlTransformToHyprutils((wl_output_transform)transform_);

            g_logger->log(HT_LOG_DEBUG, "wayland output {}: make {} model {}", m_id, make ? make : "", model ? model : "");
        });
}

uint32_t CWaylandOutput::handle() {
    return m_id;
}

std::string CWaylandOutput::port() {
    return m_configuration.port;
}

std::string CWaylandOutput::desc() {
    return m_configuration.desc;
}

uint32_t CWaylandOutput::fps() {
    return m_configuration.fps;
}

Hyprutils::Math::Vector2D CWaylandOutput::pixelSize() {
    // handle portrait mode and flipped cases
    if (m_configuration.transform % 2 == 1)
        return {m_configuration.size.y, m_configuration.size.x};

    return m_configuration.size;
}

Hyprutils::Math::CBox CWaylandOutput::logicalBox() {
    return m_configuration.logicalBox;
}

void CWaylandOutput::initXdgOutput(SP<CCZxdgOutputManagerV1> manager) {
    m_xdgOutput = makeShared<CCZxdgOutputV1>(manager->sendGetXdgOutput(m_wlOutput->resource()));

    m_xdgOutput->setLogicalPosition([this](CCZxdgOutputV1* r, int32_t x, int32_t y) {
        m_configuration.logicalBox.x = x;
        m_configuration.logicalBox.y = y;
    });

    m_xdgOutput->setLogicalSize([this](CCZxdgOutputV1* r, int32_t width, int32_t height) {
        m_configuration.logicalBox.w = width;
        m_configuration.logicalBox.h = height;
    });
}
