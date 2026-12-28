#include "Controls.h"

namespace street
{
using namespace juce;

//============================================================================== Estado compartido
bool Shared::simulationAudible() const
{
    if (mode() == 1 || ! on (id::sim) || on (id::bypass) || proc.value (id::wet) < 0.05f) return false;
    const bool noise = proc.value (id::noise) >= 0.05f && ! on (id::noiseMute);
    return noise || device() != studio || proc.userImpulseName (studio).isNotEmpty();
}
Shared::Safety Shared::safety() const
{
    if (on (id::bypass)) return Safety::bypassed;
    if (simulationAudible()) return Safety::colouring;
    if (on (id::mono) || std::abs (proc.value (id::width) - 100.0f) > 0.5f || (! on (id::autoGain) && std::abs (proc.value (id::drive)) > 0.05f)) return Safety::warning;
    return Safety::clean;
}

//============================================================================== Knob
Knob::Knob (Shared& s, const Spec& sp) : RackItem (s), spec (sp), param (*s.proc.apvts.getParameter (sp.id))
{
    const float half = spec.lo[0] != 0 ? 64.0f : 34.0f, right = jmax (half, spec.titleX > spec.x ? 170.0f : 0.0f);
    place ({ sp.x - half, sp.y - sp.r - 14.0f, half + right, jmax (sp.valueY, sp.titleY) + 10.0f - (sp.y - sp.r - 14.0f) });
    setTitle (param.getName (64));
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}
Knob::~Knob() = default;

bool Knob::hitTest (int lx, int ly)
{
    const auto p = canvas (Point<int> (lx, ly).toFloat());
    return p.getDistanceFrom ({ spec.x, spec.y }) < spec.r + 8.0f || onValue (p);
}

String Knob::valueText() const
{
    const auto unit = param.getLabel();
    return param.getCurrentValueAsText() + (unit == "%" ? "%" : " " + unit);
}

void Knob::setNorm (float v, bool gesture)
{
    v = param.convertTo0to1 (param.convertFrom0to1 (jlimit (0.0f, 1.0f, v)));
    if (gesture) param.beginChangeGesture();
    param.setValueNotifyingHost (v);
    if (gesture) param.endChangeGesture();
}

void Knob::mouseDown (const MouseEvent& e)
{
    editor.reset();
    if (e.mods.isPopupMenu())
    {
        if (auto* ed = findParentComponentOfClass<AudioProcessorEditor>())
            if (auto* host = ed->getHostContext())
                if (auto m = host->getContextMenuForParameter (&param)) { m->showNativeMenu (ed->getLocalPoint (nullptr, e.getScreenPosition())); return; }
        showEditor();
        return;
    }
    ui.proc.rememberForUndo();
    param.beginChangeGesture();
    dragging = true;
    from = canvas (e.position);
    dragNorm = param.getValue();
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return;
    const auto p = canvas (e.position);
    dragNorm = jlimit (0.0f, 1.0f, dragNorm + ((from.y - p.y) + (p.x - from.x) * 0.5f) / 180.0f * (e.mods.isShiftDown() ? 0.2f : 1.0f));
    from = p;
    setNorm (dragNorm, false);
}

void Knob::mouseUp (const MouseEvent& e)
{
    if (! dragging) return;
    dragging = false;
    param.endChangeGesture();
    if (onValue (canvas (e.position)) && ! e.mouseWasDraggedSinceMouseDown()) showEditor();
}

void Knob::mouseDoubleClick (const MouseEvent& e)
{
    if (onValue (canvas (e.position))) return;
    setNorm (param.getDefaultValue(), ! dragging);
    dragNorm = param.getValue();
}

void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (dragging || approximatelyEqual (w.deltaY, 0.0f)) return;
    const auto now = Time::getMillisecondCounter();
    if (now - wheelTime > 900) ui.proc.rememberForUndo();
    wheelTime = now;
    const float d = (w.isReversed ? -w.deltaY : w.deltaY) * (e.mods.isShiftDown() ? 0.02f : 0.1f);
    setNorm (param.getValue() + (std::abs (d) < 0.002f ? (d > 0 ? 0.002f : -0.002f) : d), true);
}

void Knob::showEditor()
{
    editor = std::make_unique<TextEditor>();
    auto& t = *editor;
    t.setFont (ui.skin.font (13.0f, Skin::medium));
    t.setJustification (Justification::centred);
    t.setColour (TextEditor::backgroundColourId, col::field);
    t.setColour (TextEditor::textColourId, Colours::white);
    t.setColour (TextEditor::outlineColourId, col::pink);
    t.setColour (TextEditor::focusedOutlineColourId, col::pink);
    t.setBounds (Rectangle<float> (spec.x - 30.0f, spec.valueY - 9.0f, 60.0f, 18.0f).toNearestInt() - getPosition() - Point<int> (Skin::OX, Skin::OY));
    t.setBorder (BorderSize<int> (0));
    t.setIndents (2, 1);
    t.setText (param.getCurrentValueAsText(), false);
    addAndMakeVisible (t);
    t.selectAll();
    t.grabKeyboardFocus();
    auto close = [safe = SafePointer<Knob> (this)] { MessageManager::callAsync ([safe] { if (safe != nullptr) safe->editor.reset(); }); };
    t.onEscapeKey = close;
    t.onFocusLost = close;
    t.onReturnKey = [this, close]
    {
        if (editor->getText().containsAnyOf ("0123456789")) { ui.proc.rememberForUndo(); setNorm (param.getValueForText (editor->getText()), true); }
        close();
    };
}

std::unique_ptr<AccessibilityHandler> Knob::createAccessibilityHandler()
{
    struct Value final : AccessibilityValueInterface
    {
        explicit Value (Knob& o) : c (o) {}
        bool isReadOnly() const override                 { return false; }
        double getCurrentValue() const override          { return c.param.convertFrom0to1 (c.param.getValue()); }
        String getCurrentValueAsString() const override  { return c.valueText(); }
        void setValue (double v) override                { c.ui.proc.rememberForUndo(); c.setNorm (c.param.convertTo0to1 ((float) v), true); }
        void setValueAsString (const String& s) override { setValue (c.param.convertFrom0to1 (c.param.getValueForText (s))); }
        AccessibleValueRange getRange() const override
        {
            const auto& r = c.param.getNormalisableRange();
            return { { (double) r.start, (double) r.end }, (double) r.interval };
        }
        Knob& c;
    };
    return std::make_unique<AccessibilityHandler> (*this, AccessibilityRole::slider, AccessibilityActions{},
                                                   AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

void Knob::tick (float)
{
    const float n = param.getValue();
    if (exactlyEqual (n, lastNorm) && lastMode == ui.mode()) return;
    lastNorm = n;  lastMode = ui.mode();
    repaint();
}

void Knob::paint (Graphics& g)
{
    toCanvas (g);
    const auto& sk = ui.skin;
    const float n = param.getValue(), sweep = degreesToRadians (spec.arc ? 140.0f : 148.0f), at = -sweep + 2.0f * sweep * n;
    const bool idle = spec.onlyInA && ui.mode() == 1;
    const float k = idle ? 0.45f : 1.0f;

    if (spec.arc)
    {
        const float r = spec.r + 5.0f;
        Path off, onPath;
        off.addCentredArc (spec.x, spec.y, r, r, 0, -sweep, sweep, true);
        onPath.addCentredArc (spec.x, spec.y, r, r, 0, -sweep, at, true);
        g.setColour (Colour (0xff4a3440));  g.strokePath (off, PathStrokeType (3.0f));
        if (n > 0.004f) Skin::glow (g, onPath, Colour (0xffff9cbf), 3.0f, 0.5f);
    }
    else
        for (int i = 0; i <= 10; ++i)
        {
            const float an = -sweep + 2.0f * sweep * (float) i / 10.0f;
            const bool centre = i == 5;
            g.setColour (Colour (centre ? 0xffc4cad1 : 0xff8b949d).withMultipliedAlpha (k));
            const float r0 = spec.r + 2.5f, r1 = r0 + (centre ? 7.0f : 5.5f);
            g.drawLine (spec.x + r0 * std::sin (an), spec.y - r0 * std::cos (an), spec.x + r1 * std::sin (an), spec.y - r1 * std::cos (an), centre ? 2.4f : 1.1f);
        }

    {
        Graphics::ScopedSaveState ss (g);
        g.addTransform (AffineTransform::rotation (at).translated (spec.x, spec.y));
        const float r = spec.r;
        const Rectangle<float> bar (-r * 0.035f - 0.5f, -r * 0.64f, r * 0.07f + 1.0f, r * 0.46f);
        for (float e : { 2.6f, 1.3f }) { g.setColour (fade (col::hot, 0.20f * k)); g.fillRoundedRectangle (bar.expanded (e), 2.0f + e); }
        g.setColour (Colour (0xffff86b2).withMultipliedAlpha (k));  g.fillRoundedRectangle (bar, 1.0f);
        g.setColour (fade (col::hot, k));                           g.fillEllipse (-1.5f, -r * 0.86f, 3.0f, 3.0f);
    }

    const bool under = spec.titleX <= spec.x;
    if (under) sk.text (g, hover || dragging ? valueText() : String (spec.title), spec.x, spec.titleY, 12.6f, hover || dragging ? col::soft : col::text, Justification::centred, Skin::medium);
    else
    {
        sk.text (g, spec.title, spec.titleX, spec.titleY, 14.2f, fade (col::text, idle ? 0.55f : 1.0f), Justification::left, Skin::medium);
        sk.text (g, valueText(), spec.x, spec.valueY, 11.8f, fade (Colour (0xffff9cbf), idle ? 0.5f : 1.0f), Justification::centred, Skin::medium);
        sk.text (g, spec.lo, spec.x - 43.0f, 670.5f, 11.6f, fade (col::dim, k));
        sk.text (g, spec.hi, spec.x + 43.0f, 670.5f, 11.6f, fade (col::dim, k));
    }
}

//============================================================================== Button
Button::Button (Shared& s, Rectangle<float> r, std::function<String()> l, std::function<bool()> on, std::function<void()> c, float size, Colour t)
    : RackItem (s), area (r), label (std::move (l)), lit (std::move (on)), click (std::move (c)), px (size), tint (t)
{
    place (r.expanded (8.0f));
    setMouseCursor (MouseCursor::PointingHandCursor);
    setTitle (label());
}
void Button::mouseUp (const MouseEvent& e)
{
    const bool hit = down && getLocalBounds().contains (e.getPosition());
    down = false;
    repaint();
    if (hit) click();
}
std::unique_ptr<AccessibilityHandler> Button::createAccessibilityHandler()
{
    return std::make_unique<AccessibilityHandler> (*this, AccessibilityRole::button,
                                                   AccessibilityActions().addAction (AccessibilityActionType::press, [this] { click(); }));
}
void Button::tick (float)
{
    const auto key = label() + (lit() ? "1" : "0") + (dimmed && dimmed() ? "d" : "");
    if (key != lastKey) { lastKey = key; repaint(); }
}
void Button::paint (Graphics& g)
{
    toCanvas (g);
    const bool l = lit();
    const float k = dimmed && dimmed() ? 0.5f : 1.0f;
    if (k < 1.0f) g.beginTransparencyLayer (k);
    Skin::button (g, area, l, hover, down, tint);
    if (px > 0) ui.skin.text (g, label(), area.getCentreX(), area.getCentreY(), px, l ? col::ink : hover ? Colours::white : Colour (0xffd3d6da), Justification::centred, l ? Skin::bold : Skin::medium);
    if (k < 1.0f) g.endTransparencyLayer();
}

//============================================================================== DeviceButton
DeviceButton::DeviceButton (Shared& s, int d) : RackItem (s), device (d), area (265.5f + 118.0f * (float) d, 479, 105.5f, 78.5f)
{
    place (area.expanded (12.0f));
    setTitle (deviceName (d));
    setMouseCursor (MouseCursor::PointingHandCursor);
    view = onlyA;
}
void DeviceButton::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (menu) menu (device); return; }
    if (ui.device() == device && ui.on (id::sim)) return;
    ui.proc.rememberForUndo();
    ui.proc.setFromGui (id::device, (float) device);
    ui.proc.setFromGui (id::sim, 1);
}
void DeviceButton::tick (float dt)
{
    const bool on = ui.device() == device, live = ui.on (id::sim) && ! ui.on (id::bypass);
    const float l = approach (lit, on ? 1.0f : 0.0f, dt, 16.0f);
    const int key = roundToInt (l * 60.0f) + (live ? 100 : 0);
    if (key != lastKey) { lit = l; lastKey = key; repaint(); }
}
void DeviceButton::paint (Graphics& g)
{
    toCanvas (g);
    const bool live = ui.on (id::sim) && ! ui.on (id::bypass);
    const auto r = area;
    if (lit > 0.01f && live) for (float e : { 11.0f, 8.0f, 5.0f, 2.5f }) { g.setColour (fade (col::hot, 0.10f * lit)); g.fillRoundedRectangle (r.expanded (e), 6.0f + e); }
    g.setColour (Colour (0xff0b0e12));  g.fillRoundedRectangle (r.expanded (2.4f), 8.0f);
    const auto offTop = device == studio ? Colour (0xff9a8690) : Colour (0xffffd3e0), offBot = device == studio ? Colour (0xff7e6b75) : Colour (0xffeea3bb);
    auto top = offTop.interpolatedWith (Colour (0xffff63a3), lit), bot = offBot.interpolatedWith (Colour (0xfff0327f), lit);
    if (! live) { top = top.interpolatedWith (Colour (0xff4b444c), 0.62f); bot = bot.interpolatedWith (Colour (0xff3a343b), 0.62f); }
    if (hover) { top = top.brighter (0.10f); bot = bot.brighter (0.10f); }
    g.setGradientFill (ColourGradient (top, 0, r.getY(), bot, 0, r.getBottom(), false));  g.fillRoundedRectangle (r, 5.5f);
    ColourGradient shine (Colours::white.withAlpha (0.28f), r.getCentreX(), r.getCentreY() - 6.0f, Colours::white.withAlpha (0.0f), r.getCentreX() + 52.0f, r.getCentreY(), true);
    g.setGradientFill (shine);  g.fillRoundedRectangle (r, 5.5f);
    g.setColour (Colours::white.withAlpha (0.30f));  g.drawRoundedRectangle (r.reduced (1.6f), 4.5f, 1.0f);
    const auto ink = live ? Colour (0xff4b1a2e) : Colour (0xff211a20);
    icon (g, r.getCentreX(), 510.0f, ink, bot.interpolatedWith (top, 0.6f));
    ui.skin.text (g, deviceName (device), r.getCentreX(), 541.5f, 12.4f, ink, Justification::centred, Skin::medium);
    if (ui.proc.userImpulseName (device).isNotEmpty()) { g.setColour (ink); g.fillEllipse (r.getRight() - 14.0f, r.getY() + 7.0f, 6, 6); }
}
void DeviceButton::icon (Graphics& g, float cx, float cy, Colour ink, Colour paper) const
{
    auto box = [&] (float x, float y, float w, float h, float rad, Colour c) { g.setColour (c); g.fillRoundedRectangle (cx + x, cy + y, w, h, rad); };
    auto dot = [&] (float x, float y, float r, Colour c) { g.setColour (c); g.fillEllipse (cx + x - r, cy + y - r, 2 * r, 2 * r); };
    auto speaker = [&] (float x, float y, float w, float h, float big, float small)
    { box (x - w * 0.5f, y - h * 0.5f, w, h, 2.2f, ink); dot (x, y - h * 0.5f + small + 3.6f, small, paper); dot (x, y - h * 0.5f + small + 3.6f, small * 0.42f, ink);
      dot (x, y + h * 0.5f - big - 3.6f, big, paper); dot (x, y + h * 0.5f - big - 3.6f, big * 0.48f, ink); };
    switch (device)
    {
        case studio: speaker (0, 0, 25, 37, 8.0f, 3.7f);  break;
        case china:  speaker (0, 0, 25, 37, 8.0f, 3.7f);  dot (-9, 15.0f, 1.1f, paper);  dot (9, 15.0f, 1.1f, paper);  break;
        case car:
        {
            Path p;  p.startNewSubPath (-13.5f, -5);  p.quadraticTo (-11, -15.5f, -8, -15.5f);  p.lineTo (8, -15.5f);  p.quadraticTo (11, -15.5f, 13.5f, -5);
            p.quadraticTo (20, -3, 20, 3);  p.lineTo (20, 14);  p.quadraticTo (20, 16, 18, 16);  p.lineTo (15, 16);  p.quadraticTo (13, 16, 13, 14);  p.lineTo (13, 11.5f);
            p.lineTo (-13, 11.5f);  p.lineTo (-13, 14);  p.quadraticTo (-13, 16, -15, 16);  p.lineTo (-18, 16);  p.quadraticTo (-20, 16, -20, 14);  p.lineTo (-20, 3);  p.quadraticTo (-20, -3, -13.5f, -5);  p.closeSubPath();
            const auto t = AffineTransform::translation (cx, cy);
            g.setColour (ink);  g.fillPath (p, t);
            Path glass;  glass.startNewSubPath (-10.6f, -5.4f);  glass.quadraticTo (-9, -12.6f, -7, -12.6f);  glass.lineTo (7, -12.6f);  glass.quadraticTo (9, -12.6f, 10.6f, -5.4f);  glass.closeSubPath();
            g.setColour (paper);  g.fillPath (glass, t);
            Path lamp;  lamp.addEllipse (-17, -0.5f, 8.5f, 5.4f);  lamp.addEllipse (8.5f, -0.5f, 8.5f, 5.4f);  g.fillPath (lamp, t);
            g.fillRoundedRectangle (cx - 6, cy + 5.6f, 12, 2, 1);
            g.setColour (ink);  g.fillEllipse (cx - 22, cy - 7.5f, 6, 3.6f);  g.fillEllipse (cx + 16, cy - 7.5f, 6, 3.6f);
            break;
        }
        case phone:
            box (-10.5f, -18.5f, 21, 37, 3.6f, ink);  box (-8.2f, -13.6f, 16.4f, 26, 0.8f, paper);  box (-3, -16.9f, 6, 1.5f, 0.7f, paper);  box (-1.9f, 14.2f, 3.8f, 2.6f, 1.2f, paper);  break;
        case tv:
            box (-22, -16.5f, 44, 28, 2, ink);  box (-19.8f, -14.3f, 39.6f, 23.6f, 0.8f, paper);  box (-3.5f, 11, 7, 4, 0, ink);  box (-10.5f, 14.4f, 21, 2.4f, 1.1f, ink);  break;
        case laptop:
        {
            box (-17, -15.5f, 34, 24, 2.2f, ink);  box (-14.6f, -13.1f, 29.2f, 19.4f, 0.6f, paper);
            Path b;  b.startNewSubPath (-18, 9.8f);  b.lineTo (18, 9.8f);  b.lineTo (23, 15);  b.quadraticTo (23, 16.8f, 21, 16.8f);  b.lineTo (-21, 16.8f);  b.quadraticTo (-23, 16.8f, -23, 15);  b.closeSubPath();
            g.setColour (ink);  g.fillPath (b, AffineTransform::translation (cx, cy));  box (-5, 13.6f, 10, 1.5f, 0.7f, paper);
            break;
        }
        default: speaker (-16.5f, 5.0f, 14, 27, 4.2f, 2.5f);  speaker (16.5f, 5.0f, 14, 27, 4.2f, 2.5f);  speaker (0, 0, 17, 37, 5.4f, 3.0f);  break;
    }
}

//============================================================================== Slide
Slide::Slide (Shared& s, const char* p, Rectangle<float> r) : RackItem (s), pid (p), area (r)
{
    place (r.expanded (9.0f));
    setMouseCursor (MouseCursor::PointingHandCursor);
    pos = ui.on (pid) ? 1.0f : 0.0f;
}
void Slide::tick (float dt)
{
    const float p = approach (pos, ui.on (pid) ? 1.0f : 0.0f, dt, 18.0f);
    if (! exactlyEqual (p, pos) || first) { pos = p; first = false; repaint(); }
}
void Slide::paint (Graphics& g)
{
    toCanvas (g);
    const float rad = area.getHeight() * 0.5f;
    g.setColour (Colour (0xff0f1317));  g.fillRoundedRectangle (area, rad);
    g.setColour (Colour (0xff4d3a44));  g.drawRoundedRectangle (area, rad, 1.0f);
    const float x = area.getX() + rad + (area.getWidth() - 2 * rad) * pos, y = area.getCentreY(), r = rad - 2.0f;
    if (pos > 0) for (float e : { 14.0f, 11.5f }) { g.setColour (fade (col::hot, 0.16f * pos)); g.fillEllipse (x - e, y - e, 2 * e, 2 * e); }
    g.setColour (Colour (0xff77808a).interpolatedWith (Colour (0xffff7fb0), pos));  g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
    g.setColour (Colours::white.withAlpha (0.25f));  g.drawEllipse (x - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, 1.0f);
}

//============================================================================== LevelMeter
LevelMeter::LevelMeter (Shared& s, bool input) : RackItem (s), source (input ? s.proc.engine.meters.in : s.proc.engine.meters.out), x (input ? 198.0f : 1118.0f), name (input ? "INPUT" : "OUTPUT")
{
    place ({ x - 14.0f, 140, 58, 324 });
    setInterceptsMouseClicks (false, false);
}
static int segmentFor (float db) { return roundToInt (jlimit (0.0f, 1.0f, (db + 54.0f) / 57.0f) * 52.0f); }
void LevelMeter::tick (float dt)
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float now = Decibels::gainToDecibels (source[c].load (std::memory_order_relaxed), -90.0f);
        db[c] = now > db[c] ? now : jmax (now, db[c] - 26.0f * dt);
        if (now >= hold[c]) { hold[c] = now; wait[c] = 1.4f; } else if ((wait[c] -= dt) < 0) hold[c] = jmax (now, hold[c] - 18.0f * dt);
        const int k = segmentFor (db[c]), h = segmentFor (hold[c]);
        if (k != key[c] || h != keyHold[c]) { key[c] = k; keyHold[c] = h; changed = true; }
    }
    if (changed) repaint();
}
void LevelMeter::paint (Graphics& g)
{
    toCanvas (g);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < segments; ++i)
        {
            const float t = (float) i / (float) (segments - 1), dbAt = -54.0f + 57.0f * (float) (i + 1) / (float) segments;
            const auto on = dbAt > -0.1f ? Colour (0xffff4a4a) : dbAt > -10.0f ? Colour (0xfff7a842).interpolatedWith (Colour (0xffffc468), jlimit (0.0f, 1.0f, (dbAt + 10.0f) / 10.0f))
                                         : Colour (0xffe2347f).interpolatedWith (Colour (0xfff7a9c8), jlimit (0.0f, 1.0f, t * 1.35f));
            const bool lit = i < key[c] || (i == keyHold[c] - 1 && keyHold[c] > 0);
            const Rectangle<float> r (x + 17.0f * (float) c, 430.3f - 5.45f * (float) i, 11.0f, 3.2f);
            if (lit) { g.setColour (fade (on, 0.16f)); g.fillRect (r.expanded (2.0f, 1.1f)); }
            g.setColour (lit ? on : on.interpolatedWith (Colour (0xff1c1c23), 0.76f));
            g.fillRect (r);
        }
    ui.skin.text (g, name, x + 14.0f, 455, 12.4f, col::dim, Justification::centred);
}

//============================================================================== SafetyBanner
SafetyBanner::SafetyBanner (Shared& s) : RackItem (s) { place (area.expanded (9.0f)); setTitle ("Export safety"); }
void SafetyBanner::tick (float dt)
{
    const auto st = ui.safety();
    phase = st == Shared::Safety::colouring ? std::fmod (phase + dt * 0.9f, 1.0f) : 0.0f;
    const int key = (int) st * 1000 + (ui.on (id::guard) ? 500 : 0) + (ui.on (id::eqOn) ? 250 : 0) + (ui.on (id::mono) ? 125 : 0) + (ui.mode() * 62) + roundToInt (phase * 24.0f);
    if (key != lastKey) { lastKey = key; repaint(); }
}
void SafetyBanner::paint (Graphics& g)
{
    toCanvas (g);
    const auto st = ui.safety();
    const bool hot = st == Shared::Safety::colouring;
    const auto c = hot ? Colour (0xffff3b46) : st == Shared::Safety::warning ? col::amber : st == Shared::Safety::bypassed ? Colour (0xff9aa3ad) : col::green;
    const float pulse = hot ? 0.5f + 0.5f * std::cos (MathConstants<float>::twoPi * phase) : 0.0f;
    if (hot) for (float e : { 8.0f, 5.0f, 2.5f }) { g.setColour (fade (c, 0.05f + 0.09f * pulse)); g.fillRoundedRectangle (area.expanded (e), 5.0f + e); }
    g.setColour (Colour (0xff0e1216));  g.fillRoundedRectangle (area.expanded (1.2f), 6.0f);
    if (hot) g.setGradientFill (ColourGradient (Colour (0xffc01f38).interpolatedWith (Colour (0xffff3f55), pulse), 0, area.getY(), Colour (0xff8a1029).interpolatedWith (Colour (0xffc8203c), pulse), 0, area.getBottom(), false));
    else     g.setColour (c.interpolatedWith (Colour (0xff12171c), 0.86f));
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (fade (hot ? Colour (0xffffb0b8) : c, hot ? 0.9f : 0.75f));  g.drawRoundedRectangle (area.reduced (0.6f), 4.6f, 1.2f);

    const float ix = area.getX() + 20.0f, iy = area.getCentreY();
    const auto ink = hot ? Colours::white : c;
    g.setColour (ink);
    if (hot || st == Shared::Safety::warning)
    {
        Path t;  t.addTriangle (ix, iy - 9.5f, ix + 10.5f, iy + 8.5f, ix - 10.5f, iy + 8.5f);
        g.strokePath (t, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        g.fillRoundedRectangle (ix - 1.0f, iy - 3.6f, 2.0f, 6.4f, 1.0f);  g.fillEllipse (ix - 1.2f, iy + 4.4f, 2.4f, 2.4f);
    }
    else
    {
        g.drawEllipse (ix - 9, iy - 9, 18, 18, 1.7f);
        Path t;
        if (st == Shared::Safety::clean) { t.startNewSubPath (ix - 4.5f, iy + 0.2f);  t.lineTo (ix - 1.2f, iy + 3.6f);  t.lineTo (ix + 4.8f, iy - 3.4f); }
        else                             { t.startNewSubPath (ix - 4.5f, iy);  t.lineTo (ix + 4.5f, iy); }
        g.strokePath (t, PathStrokeType (1.9f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    String a, b;
    const bool guard = ui.on (id::guard);
    switch (st)
    {
        case Shared::Safety::colouring: a = "SIMULATION ON - DO NOT EXPORT";  b = guard ? "Click to bypass. Offline export protected" : "Click to bypass. Export Guard is OFF";  break;
        case Shared::Safety::warning:   a = ui.on (id::mono) ? "MONO CHECK IS ON" : std::abs (ui.proc.value (id::width) - 100.0f) > 0.5f ? "STEREO WIDTH CHANGED" : "DRIVE CHANGES THE LEVEL";
                                        b = "This will be printed on export";  break;
        case Shared::Safety::bypassed:  a = "PLUGIN BYPASSED";  b = "Output is identical to the input";  break;
        case Shared::Safety::clean:     a = "CLEAN OUTPUT - SAFE TO EXPORT";
                                        b = ui.mode() == 1 ? (ui.on (id::eqOn) ? "Analysis view. EQ is part of the output" : "Analysis view. EQ bypassed")
                                                           : ui.on (id::sim) ? "Studio reference, no coloration" : "Simulation and noise bypassed";  break;
    }
    ui.skin.text (g, a, area.getX() + 38.0f, area.getY() + 12.5f, 11.9f, hot ? Colours::white : c, Justification::left, Skin::bold);
    ui.skin.text (g, b, area.getX() + 38.0f, area.getY() + 26.5f, 10.4f, hot ? Colour (0xffffdce0) : col::dim, Justification::left);

    // escudo: Export Guard
    const float sx = area.getRight() - 15.0f;
    Path sh;  sh.startNewSubPath (sx, iy - 8);  sh.lineTo (sx + 6.5f, iy - 5.5f);  sh.lineTo (sx + 6.5f, iy);  sh.quadraticTo (sx + 5.5f, iy + 5.5f, sx, iy + 8.5f);  sh.quadraticTo (sx - 5.5f, iy + 5.5f, sx - 6.5f, iy);  sh.lineTo (sx - 6.5f, iy - 5.5f);  sh.closeSubPath();
    if (guard) { g.setColour (fade (ink, 0.95f)); g.fillPath (sh); g.setColour (hot ? Colour (0xffb01c34) : Colour (0xff12201a)); Path t; t.startNewSubPath (sx - 3, iy); t.lineTo (sx - 0.8f, iy + 2.6f); t.lineTo (sx + 3.2f, iy - 2.6f); g.strokePath (t, PathStrokeType (1.5f)); }
    else       { g.setColour (fade (ink, 0.6f)); g.strokePath (sh, PathStrokeType (1.2f)); g.drawLine (sx - 7, iy + 7, sx + 7, iy - 7, 1.4f); }
}
void SafetyBanner::mouseMove (const MouseEvent& e)
{
    const bool shield = canvas (e.position).x > area.getRight() - 28.0f;
    setMouseCursor (MouseCursor::PointingHandCursor);
    setTooltip (shield ? "Export Guard: bypasses simulation and noise by itself during an offline export" : ui.mode() == 0 ? "Bypass or restore the simulation" : "Export status");
}
void SafetyBanner::mouseDown (const MouseEvent& e)
{
    if (canvas (e.position).x > area.getRight() - 28.0f) { ui.toggle (id::guard); return; }
    if (ui.on (id::bypass)) ui.toggle (id::bypass);
    else if (ui.mode() == 0) ui.toggle (id::sim);
}

//============================================================================== PresetBox
PresetBox::PresetBox (Shared& s) : RackItem (s) { place (area.expanded (3.0f)); setTitle ("Presets"); setMouseCursor (MouseCursor::PointingHandCursor); }
void PresetBox::tick (float) { if (ui.proc.presetName != last) { last = ui.proc.presetName; repaint(); } }
void PresetBox::paint (Graphics& g)
{
    toCanvas (g);
    g.setColour (col::field);              g.fillRoundedRectangle (area, 5.0f);
    g.setColour (fade (col::edge, 0.8f));  g.drawRoundedRectangle (area, 5.0f, 1.0f);
    const float x = area.getRight() - 13.0f, y = area.getCentreY();
    Path p;  p.addTriangle (x - 4.5f, y - 2.5f, x + 4.5f, y - 2.5f, x, y - 8.0f);  p.addTriangle (x - 4.5f, y + 2.5f, x + 4.5f, y + 2.5f, x, y + 8.0f);
    g.setColour (col::dim);  g.fillPath (p);
    g.reduceClipRegion (area.withTrimmedRight (24).toNearestInt());
    ui.skin.text (g, ui.proc.presetName, area.getX() + 10.0f, y, 14.4f, col::text, Justification::left);
}
void PresetBox::mouseDown (const MouseEvent&)
{
    PopupMenu m;
    m.addSectionHeader ("Listening situations");
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i)
        m.addItem (f[(size_t) i].name, true, ui.proc.presetName == f[(size_t) i].name, [this, i] { ui.proc.applyFactoryPreset (i); });
    if (const auto files = UserPresets::list(); ! files.isEmpty())
    {
        m.addSectionHeader ("User");
        for (const auto& file : files)
            m.addItem (file.getFileNameWithoutExtension(), true, ui.proc.presetName == file.getFileNameWithoutExtension(), [this, file] { ui.proc.loadUserPreset (file); });
    }
    m.addSeparator();
    if (addExtras) addExtras (m);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (*this).withMinimumWidth (getScreenBounds().getWidth()).withDeletionCheck (*this));
}
} // namespace street
