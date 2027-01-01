#include "Tricks.hpp"
#include "core/AnimationManager.hpp"
#include <core/InternalBackend.hpp>
#include <palette/ConfigManager.hpp>
#include <system/Icons.hpp>

using namespace Hyprtoolkit::Tests::Tricks;
using namespace Hyprtoolkit::Tests;
using namespace Hyprutils::Memory;

void Tricks::createBackendSupport() {
    g_logger = makeShared<CLogger>();
    g_config = makeShared<CConfigManager>();
    g_config->parse();

    // that's the config of whoever runs this
    g_config->m_config->parseDynamic("smooth_scroll", "1");
    g_config->m_config->parseDynamic("kinetic_scroll", "1");

    g_palette          = CPalette::palette();
    g_iconFactory      = SP<CSystemIconFactory>(new CSystemIconFactory());
    g_animationManager = makeShared<CHTAnimationManager>();
}

void Tricks::advanceAnimations(float progress) {
    // a copy, ending one takes it out
    const auto ACTIVE = g_animationManager->m_vActiveAnimatedVariables;
    for (const auto& var : ACTIVE) {
        const auto FLOAT = var ? dynamic_cast<CAnimatedVariable<float>*>(var.get()) : nullptr;
        if (!FLOAT)
            continue;

        if (progress >= 1.F) {
            FLOAT->warp();
            continue;
        }

        FLOAT->value() = FLOAT->begun() + ((FLOAT->goal() - FLOAT->begun()) * progress);
        FLOAT->onUpdate();
    }
}
