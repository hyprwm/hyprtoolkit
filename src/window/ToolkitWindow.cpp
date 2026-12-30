#include "ToolkitWindow.hpp"

#include <utility>

#include "../core/InternalBackend.hpp"
#include "../layout/Positioner.hpp"
#include "../core/AnimationManager.hpp"
#include "../element/Element.hpp"
#include "../element/text/Text.hpp"
#include "../element/rectangle/Rectangle.hpp"
#include "../Macros.hpp"

#include <hyprtoolkit/core/Timer.hpp>

#include <algorithm>

using namespace Hyprtoolkit;

constexpr auto   MULTI_CLICK_TIME     = std::chrono::milliseconds(400);
constexpr double MULTI_CLICK_DISTANCE = 5.0;

struct Hyprtoolkit::SToolkitWindowData {
    void         lock(const Hyprutils::Math::Vector2D& coord = {});
    void         unlock();

    size_t       cursorFocusLocks = 0;
    WP<IElement> self;
};

void SToolkitWindowData::lock(const Hyprutils::Math::Vector2D& coord) {
    cursorFocusLocks++;

    if (cursorFocusLocks == 1)
        self->impl->m_externalEvents.mouseEnter.emit(coord);
}

void SToolkitWindowData::unlock() {
    RASSERT(cursorFocusLocks, "SToolkitWindowData::unlock() on no locks");
    cursorFocusLocks--;

    if (!cursorFocusLocks && !self->impl->window.expired())
        self->impl->m_externalEvents.mouseLeave.emit();
}

SToolkitFocusLock::SToolkitFocusLock(SP<IElement> e, const Hyprutils::Math::Vector2D& coord) : m_el(e) {
    m_el->impl->toolkitWindowData->lock(coord);
}

SToolkitFocusLock::~SToolkitFocusLock() {
    if (m_el)
        m_el->impl->toolkitWindowData->unlock();
}

void IToolkitWindow::damage(Hyprutils::Math::CRegion&& rg) {
    rg.scale(scale());

    if (m_damageRing.damage(std::move(rg)))
        scheduleFrame();
}

void IToolkitWindow::damageEntire() {
    m_opaqueRegionDirty = true;
    m_damageRing.damageEntire();

    scheduleFrame();
}

void IToolkitWindow::scheduleFrame() {
    m_needsFrame = true;

    if (m_scheduledRender) {
        TRACE(g_logger->log(HT_LOG_TRACE, "scheduleFrame: skipping, already scheduled"));
        return;
    }

    TRACE(g_logger->log(HT_LOG_TRACE, "scheduleFrame: scheduling frame"));

    m_scheduledRender = true;
    g_backend->addIdle([this, self = m_self] {
        if (!self)
            return;

        TRACE(g_logger->log(HT_LOG_TRACE, "scheduleFrame: idle fired, rendering. Needs frame: {}", m_needsFrame));

        m_scheduledRender = false;
        render();
    });
}

void IToolkitWindow::onPreRender() {
    g_animationManager->tick();

    // elements that got removed or hidden lose the keyboard. Not right away, taking one out and adding it back is fine
    if (m_keyboardFocus && !reachable(m_keyboardFocus)) {
        unfocusKeyboard();
        resetIM();
    }

    // simplify repositions: step 1, expand ancestors
    for (auto& e : m_needsReposition) {
        if (!e)
            continue;
        while (e->impl->parent && e->impl->parent->positioningDependsOnChild()) {
            e = e->impl->parent;
        }
    }

    // step 2: many will be repeated. Only calculate those that don't have any parent above already
    // scheduled
    std::erase_if(m_needsReposition, [this](WP<IElement> e) {
        if (!e)
            return true;

        while (e->impl->parent) {
            if (std::ranges::find(m_needsReposition, e->impl->parent) != m_needsReposition.end())
                return true;

            e = e->impl->parent.lock();
        }

        return false;
    });

    // step 3: eliminate same-parent nodes
    // since repositionNeeded will reposition the parent's children,
    // we don't need to do it 200 times if the parent has 200 children and all need a reposition
    std::vector<WP<IElement>> parents;
    parents.reserve(m_needsReposition.size());
    std::erase_if(m_needsReposition, [&parents](WP<IElement> e) {
        if (!e->impl->parent)
            return false;

        if (std::ranges::contains(parents, e->impl->parent))
            return true;

        parents.emplace_back(e->impl->parent);
        return false;
    });

    // step 4: grab what we need now so that anything scheduled during this pass will be
    // picked up in the next frame
    const auto needed = std::exchange(m_needsReposition, {});
    for (const auto& e : needed) {
        // laying out the ones before it can drop it, e.g. a list's old items
        const auto ELEMENT = e.lock();
        if (!ELEMENT)
            continue;

        g_positioner->repositionNeeded(ELEMENT);
    }

    // what's under a still cursor might have moved, e.g. when scrolling
    if (!needed.empty() && m_mouseInside)
        updateFocus(m_mousePos);
}

bool IToolkitWindow::reachable(const WP<IElement>& el) const {
    return el && el->impl->window == m_self && el->impl->shown();
}

void IToolkitWindow::scheduleReposition(WP<IElement> e) {
    // these can pile up, as we might not render for a while
    if (!std::ranges::contains(m_needsReposition, e))
        m_needsReposition.emplace_back(e);

    scheduleFrame();
}

void IToolkitWindow::initElementIfNeeded(SP<IElement> e) {
    if (e->impl->toolkitWindowData)
        return;

    e->impl->toolkitWindowData       = makeUnique<SToolkitWindowData>();
    e->impl->toolkitWindowData->self = e;
}

// whether the point is on a shown element, and not clipped away by a parent
static bool hitTest(const SP<IElement>& el, const Hyprutils::Math::Vector2D& coords) {
    if (!el->impl->position.containsPoint(coords) || !el->impl->shown())
        return false;

    for (auto parent = el->impl->parent; parent; parent = parent->impl->parent) {
        if (parent->impl->clipChildren && !parent->impl->position.containsPoint(coords))
            return false;
    }

    return true;
}

// the outermost overlay it's in, or that it is
static SP<IElement> overlayOf(SP<IElement> element) {
    SP<IElement> overlay;
    for (; element; element = element->impl->parent.lock()) {
        if (element->impl->overlay)
            overlay = element;
    }

    return overlay;
}

static bool isWithin(SP<IElement> element, const SP<IElement>& ancestor) {
    for (; element; element = element->impl->parent.lock()) {
        if (element == ancestor)
            return true;
    }

    return false;
}

void IToolkitWindow::updateFocus(const Hyprutils::Math::Vector2D& coords) {
    m_mousePos = coords;

    SP<IElement>              el, tooltipEl;
    std::vector<SP<IElement>> alwaysHover;
    // what's on top gets it
    m_rootElement->impl->stackingOrder([&el, &tooltipEl, &alwaysHover, coords](SP<IElement> current) {
        const bool acceptsMouse = current->acceptsMouseInput();

        if ((!acceptsMouse && !current->impl->hasTooltip) || !hitTest(current, coords))
            return;

        if (current->impl->hasTooltip)
            tooltipEl = current;

        if (!acceptsMouse)
            return;

        el = current;
        if (current->alwaysGetMouseInput())
            alwaysHover.emplace_back(current);
    });

    // an overlay hides what's under it from the mouse, and what it's in stays hovered with it, like with any child
    if (const auto OVERLAY = overlayOf(el); OVERLAY) {
        std::erase_if(alwaysHover, [&OVERLAY](const auto& e) { return !isWithin(e, OVERLAY); });

        for (auto parent = OVERLAY->impl->parent.lock(); parent; parent = parent->impl->parent.lock()) {
            if (parent->acceptsMouseInput() && parent->alwaysGetMouseInput())
                alwaysHover.insert(alwaysHover.begin(), parent);
        }
    }

    if (!m_mouseIsDown)
        updateTooltipTarget(tooltipEl);

    const bool mainChanged = el != (m_mainHoverElement ? m_mainHoverElement->m_el : WP<IElement>{}) && !m_mouseIsDown /* Lock focus while mouse is down */;

    // release whatever is no longer hovered first, so all leaves come before any enters
    if (mainChanged)
        m_mainHoverElement.reset();

    std::erase_if(m_hoveredElements, [&alwaysHover](const auto& lock) { return !std::ranges::contains(alwaysHover, lock->m_el.lock()); });

    // the surviving locks keep their elements hovered, so these won't enter them again
    std::vector<SP<SToolkitFocusLock>> hovered;
    for (const auto& e : alwaysHover) {
        initElementIfNeeded(e);
        hovered.emplace_back(makeShared<SToolkitFocusLock>(e, coords - e->impl->position.pos()));
    }

    m_hoveredElements = std::move(hovered);

    if (!mainChanged) {
        if (m_pointerFn)
            setCursor(m_pointerFn());
        return;
    }

    if (el) {
        initElementIfNeeded(el);
        m_mainHoverElement = makeShared<SToolkitFocusLock>(el, coords - el->impl->position.pos());
    }

    refreshCursor();
}

void IToolkitWindow::refreshCursor() {
    const auto EL = m_mainHoverElement ? m_mainHoverElement->m_el.lock() : nullptr;

    m_pointerFn = EL && !EL->impl->userPointerShape ? EL->pointerShapeFn() : nullptr;

    if (m_pointerFn)
        setCursor(m_pointerFn());
    else if (EL)
        setCursor(EL->impl->userPointerShape.value_or(EL->pointerShape()));
    else
        setCursor(HT_POINTER_ARROW);
}

void IToolkitWindow::updateTooltipTarget(SP<IElement> el) {
    if (el == m_tooltip.hoverElement)
        return;

    m_tooltip.hoverElement = el;

    // the backend holds its own ref, so the old timer has to be stopped explicitly
    if (m_tooltip.hoverTooltipTimer)
        m_tooltip.hoverTooltipTimer->cancel();

    m_tooltip.hoverTooltipTimer.reset();

    if (!el)
        return;

    m_tooltip.hoverTooltipTimer = g_backend->addTimer(
        std::chrono::milliseconds(1000),
        [this, self = m_self](ASP<CTimer> s, void*) {
            if (!self || !reachable(m_tooltip.hoverElement) || !m_tooltip.hoverElement->impl->hasTooltip)
                return;

            openTooltip(m_tooltip.hoverElement->impl->tooltip, m_mousePos);
        },
        nullptr);
}

void IToolkitWindow::mouseEnter(const Hyprutils::Math::Vector2D& local) {
    m_mouseInside = true;
    updateFocus(local);

    if (m_mainHoverElement && m_mainHoverElement->m_el)
        m_mainHoverElement->m_el->impl->m_externalEvents.mouseMove.emit(local - m_mainHoverElement->m_el->impl->position.pos());

    for (const auto& e : m_hoveredElements) {
        if (!e->m_el || (m_mainHoverElement && e->m_el == m_mainHoverElement->m_el))
            continue;
        e->m_el->impl->m_externalEvents.mouseMove.emit(local - e->m_el->impl->position.pos());
    }
}

void IToolkitWindow::mouseMove(const Hyprutils::Math::Vector2D& local) {
    updateFocus(local);

    if (m_tooltip.tooltipPopup)
        closeTooltip();

    if (m_tooltip.hoverTooltipTimer)
        m_tooltip.hoverTooltipTimer->updateTimeout(std::chrono::seconds(1));

    if (m_mainHoverElement && m_mainHoverElement->m_el)
        m_mainHoverElement->m_el->impl->m_externalEvents.mouseMove.emit(local - m_mainHoverElement->m_el->impl->position.pos());

    for (const auto& e : m_hoveredElements) {
        if (!e->m_el || (m_mainHoverElement && e->m_el == m_mainHoverElement->m_el))
            continue;
        e->m_el->impl->m_externalEvents.mouseMove.emit(local - e->m_el->impl->position.pos());
    }
}

void IToolkitWindow::mouseButton(const Input::eMouseButton button, bool state) {
    m_events.mouseButton.emit(button, state);

    // what's under the cursor might have been removed or hidden since it last moved
    if (state && m_mainHoverElement && !reachable(m_mainHoverElement->m_el))
        updateFocus(m_mousePos);

    m_mouseIsDown = state;

    if (state) {
        if (m_mainHoverElement && m_mainHoverElement->m_el && m_mainHoverElement->m_el->acceptsKeyboardInput() && m_keyboardFocus != m_mainHoverElement->m_el) {
            // enter this element
            if (m_keyboardFocus)
                m_keyboardFocus->impl->m_externalEvents.keyboardLeave.emit();
            m_keyboardFocus = m_mainHoverElement->m_el;
            m_keyboardFocus->impl->m_externalEvents.keyboardEnter.emit();
        } else if (!m_mainHoverElement || m_keyboardFocus != m_mainHoverElement->m_el) {
            if (m_keyboardFocus)
                m_keyboardFocus->impl->m_externalEvents.keyboardLeave.emit();
            m_keyboardFocus.reset();
        }
    }

    if (state)
        trackClick(button);

    const auto COUNT = m_lastClick.button == button ? m_lastClick.count : 1;
    const auto MODS  = g_backend ? g_backend->currentModifiers() : 0;

    // takes a ref, handlers can drop the last one
    const auto emitTo = [&](const SP<IElement> el) {
        el->impl->m_externalEvents.mouseButton.emit(button, state);
        el->impl->m_externalEvents.mouseButton2.emit({
            .button     = button,
            .down       = state,
            .local      = m_mousePos - el->impl->position.pos(),
            .modMask    = MODS,
            .clickCount = COUNT,
        });
    };

    if (m_mainHoverElement && m_mainHoverElement->m_el)
        emitTo(m_mainHoverElement->m_el.lock());

    for (const auto& e : m_hoveredElements) {
        if (!e->m_el || (m_mainHoverElement && e->m_el == m_mainHoverElement->m_el))
            continue;
        emitTo(e->m_el.lock());
    }
}

void IToolkitWindow::trackClick(Input::eMouseButton button) {
    const auto EL  = m_mainHoverElement ? m_mainHoverElement->m_el : WP<IElement>{};
    const auto NOW = std::chrono::steady_clock::now();

    const bool REPEATED = m_lastClick.button == button && m_lastClick.el == EL && NOW - m_lastClick.time <= MULTI_CLICK_TIME &&
        m_lastClick.pos.distanceSq(m_mousePos) <= MULTI_CLICK_DISTANCE * MULTI_CLICK_DISTANCE;

    m_lastClick = {
        .button = button,
        .el     = EL,
        .pos    = m_mousePos,
        .time   = NOW,
        .count  = REPEATED ? m_lastClick.count + 1 : 1,
    };
}

void IToolkitWindow::mouseAxis(const Input::SAxisEvent& ev) {

    if (m_mainHoverElement && m_mainHoverElement->m_el)
        m_mainHoverElement->m_el->impl->m_externalEvents.mouseAxis.emit(ev);

    for (const auto& e : m_hoveredElements) {
        if (!e->m_el || (m_mainHoverElement && e->m_el == m_mainHoverElement->m_el))
            continue;
        e->m_el->impl->m_externalEvents.mouseAxis.emit(ev);
    }
}

void IToolkitWindow::mouseLeave() {
    // the release might never reach us
    m_mouseIsDown = false;
    m_mouseInside = false;

    m_mainHoverElement.reset();
    m_hoveredElements.clear();
    updateTooltipTarget(nullptr);
}

SP<IElement> IToolkitWindow::dropTargetAt(const Hyprutils::Math::Vector2D& coords) {
    SP<IElement> target;
    m_rootElement->impl->stackingOrder([&target, coords](SP<IElement> current) {
        if (current->impl->userRequestedDrops && hitTest(current, coords))
            target = current;
    });

    return target;
}

void IToolkitWindow::dragEnter(SP<IDragOffer> offer, const Hyprutils::Math::Vector2D& local) {
    m_drag = {.offer = offer, .pos = local};

    m_events.dragEnter.emit(SDragEvent{.offer = offer, .local = local});

    updateDropTarget(local);
}

void IToolkitWindow::dragMotion(const Hyprutils::Math::Vector2D& local) {
    if (!m_drag.offer)
        return;

    m_drag.pos = local;

    m_events.dragMotion.emit(SDragEvent{.offer = m_drag.offer, .local = local});

    updateDropTarget(local);
}

void IToolkitWindow::updateDropTarget(const Hyprutils::Math::Vector2D& coords) {
    // hold refs: handlers can drop the last one
    const auto OFFER  = m_drag.offer;
    const auto TARGET = dropTargetAt(coords);

    if (!OFFER)
        return;

    if (TARGET == m_drag.target) {
        if (TARGET)
            TARGET->impl->m_externalEvents.dragMotion.emit(SDragEvent{.offer = OFFER, .local = coords - TARGET->impl->position.pos()});
        return;
    }

    if (const auto OLD = m_drag.target.lock())
        OLD->impl->m_externalEvents.dragLeave.emit();

    // whatever the old target accepted doesn't go for the new one
    OFFER->accept(std::nullopt);
    OFFER->setActions(HT_DND_ACTION_NONE, HT_DND_ACTION_NONE);

    m_drag.target = TARGET;

    if (TARGET)
        TARGET->impl->m_externalEvents.dragEnter.emit(SDragEvent{.offer = OFFER, .local = coords - TARGET->impl->position.pos()});
}

void IToolkitWindow::dragLeave() {
    if (!m_drag.offer)
        return;

    const auto TARGET = m_drag.target.lock();
    m_drag            = {};

    if (TARGET)
        TARGET->impl->m_externalEvents.dragLeave.emit();

    m_events.dragLeave.emit();
}

void IToolkitWindow::drop() {
    if (!m_drag.offer)
        return;

    const auto DRAG   = std::exchange(m_drag, {});
    const auto TARGET = DRAG.target.lock();

    m_events.drop.emit(SDragEvent{.offer = DRAG.offer, .local = DRAG.pos});

    // it might have been removed or hidden since the last motion
    if (TARGET && reachable(TARGET))
        TARGET->impl->m_externalEvents.drop.emit(SDragEvent{.offer = DRAG.offer, .local = DRAG.pos - TARGET->impl->position.pos()});
}

SP<IDragSource> IToolkitWindow::startDrag(SDragSourceData&& data) {
    return nullptr;
}

void IToolkitWindow::setKeyFilter(std::function<bool(const Input::SKeyboardKeyEvent&)>&& fn) {
    m_keyFilter = std::move(fn);
}

void IToolkitWindow::keyboardKey(const Input::SKeyboardKeyEvent& ev) {
    // a copy, the filter can replace itself
    if (const auto FILTER = m_keyFilter; FILTER && FILTER(ev))
        return;

    m_events.keyboardKey.emit(ev);

    // hold a ref: handlers can drop the last one
    if (const auto FOCUS = m_keyboardFocus.lock(); FOCUS)
        FOCUS->impl->m_externalEvents.key.emit(ev);
}

void IToolkitWindow::unfocusKeyboard() {
    if (!m_keyboardFocus)
        return;

    m_keyboardFocus->impl->m_externalEvents.keyboardLeave.emit();
    m_keyboardFocus.reset();
}

void IToolkitWindow::setKeyboardFocus(SP<IElement> e) {
    if (m_keyboardFocus == e)
        return;

    unfocusKeyboard();

    if (!e->acceptsKeyboardInput())
        return;

    m_keyboardFocus = e;
    e->impl->m_externalEvents.keyboardEnter.emit();
}

void IToolkitWindow::setIMTo(const Hyprutils::Math::CBox& box, const std::string& str, size_t cursor) {
    ;
}

void IToolkitWindow::resetIM() {
    ;
}

Hyprutils::Math::Vector2D IToolkitWindow::cursorPos() {
    return m_mousePos;
}

void IToolkitWindow::openTooltip(const std::string& s, const Hyprutils::Math::Vector2D& pos) {
    if (m_tooltip.tooltipPopup)
        return;

    constexpr const double MAX_TOOLTIP_WIDTH = 400;

    m_tooltip.text = CTextBuilder::begin()->color([] { return g_palette->m_colors.text; })->clampSize({MAX_TOOLTIP_WIDTH, -1.F})->text(std::string{s})->commence();
    m_tooltip.bg   = CRectangleBuilder::begin()
                         ->color([] { return g_palette->m_colors.base; })
                         ->borderThickness(1)
                         ->borderColor([] { return g_palette->m_colors.base.brighten(0.2F); })
                         ->rounding(g_palette->m_vars.smallRounding)
                         ->size({CDynamicSize::HT_SIZE_PERCENT, CDynamicSize::HT_SIZE_PERCENT, {1, 1}})
                         ->commence();
    m_tooltip.bg->setReceivesMouse(true);
    m_tooltip.bg->setMouseLeave([self = m_self, this]() {
        if (!self)
            return;

        closeTooltip();
    });

    m_tooltip.text->setPositionMode(IElement::HT_POSITION_ABSOLUTE);
    m_tooltip.text->setPositionFlag(IElement::HT_POSITION_FLAG_CENTER, true);

    m_tooltip.bg->addChild(m_tooltip.text);

    const auto EXPECTED_TEXT_SIZE = m_tooltip.text->preferredSize({0, 0}).value();

    m_tooltip.tooltipPopup = reinterpretPointerCast<IToolkitWindow>(CWindowBuilder::begin()
                                                                        ->type(eWindowType::HT_WINDOW_POPUP)
                                                                        ->pos(pos)
                                                                        ->preferredSize(EXPECTED_TEXT_SIZE + Hyprutils::Math::Vector2D{30, 10})
                                                                        ->parent(m_self.lock())
                                                                        ->commence());

    if (!m_tooltip.tooltipPopup) {
        g_logger->log(HT_LOG_ERROR, "IToolkitWindow: couldn't open tooltip");
        return;
    }

    m_tooltip.tooltipPopup->m_rootElement->addChild(m_tooltip.bg);

    m_tooltip.tooltipPopup->open();
}

void IToolkitWindow::closeTooltip() {
    if (!m_tooltip.tooltipPopup)
        return;

    m_tooltip.tooltipPopup->close();
    m_tooltip.tooltipPopup.reset();
}
