#pragma once
#include "Skin.h"
#include "../PluginProcessor.h"

namespace street
{
struct Shared
{
    StreetCheckProcessor& proc;
    Skin& skin;
    int mode() const              { return on (id::mode) ? 1 : 0; }
    bool on (const char* p) const { return proc.value (p) > 0.5f; }
    int  index (const char* p) const { return juce::roundToInt (proc.value (p)); }
    int  device() const           { return index (id::device); }
    void set (const char* p, float v) { proc.rememberForUndo(); proc.setFromGui (p, v); }
    void toggle (const char* p)   { set (p, on (p) ? 0.0f : 1.0f); }

    enum class Safety { colouring, warning, clean, bypassed };
    /** Estado para el aviso de exportación. */
    Safety safety() const;
    bool simulationAudible() const;
};

/** Pieza del panel. Trabaja en coordenadas de la imagen de diseño y se redibuja solo si algo cambió. */
class RackItem : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RackItem (Shared& s) : ui (s) {}
    virtual void tick (float dt) = 0;
    void place (juce::Rectangle<float> r) { setBounds (r.translated ((float) -Skin::OX, (float) -Skin::OY).getSmallestIntegerContainer()); }
    enum View { both, onlyA, onlyB } view = both;
    bool active() const { return view == both || (view == onlyA) == (ui.mode() == 0); }
protected:
    void toCanvas (juce::Graphics& g) const { g.setOrigin (-getX() - Skin::OX, -getY() - Skin::OY); }
    juce::Point<float> canvas (juce::Point<float> local) const { return local + getPosition().toFloat() + juce::Point<float> ((float) Skin::OX, (float) Skin::OY); }
    Shared& ui;
};

/** Perilla: arrastre, rueda, doble clic, escribir el valor, menú del host y accesibilidad. */
class Knob final : public RackItem
{
public:
    struct Spec
    {
        const char *id, *title, *lo, *hi;
        float x, y, r;                   // radio de la tapa dibujada en el fondo
        float titleX, titleY, valueY;    // título a la derecha (o debajo si titleX == x)
        bool arc, bipolar, onlyInA;
    };
    Knob (Shared&, const Spec&);
    ~Knob() override;
    void paint (juce::Graphics&) override;
    void tick (float) override;
    bool hitTest (int, int) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
private:
    bool onValue (juce::Point<float> p) const { return std::abs (p.y - spec.valueY) < 9.0f && std::abs (p.x - spec.x) < 30.0f; }
    juce::String valueText() const;
    void setNorm (float, bool gesture);
    void showEditor();
    const Spec spec;
    juce::RangedAudioParameter& param;
    bool hover = false, dragging = false;
    float dragNorm = 0, lastNorm = -1;  int lastMode = -1;
    juce::uint32 wheelTime = 0;
    juce::Point<float> from;
    std::unique_ptr<juce::TextEditor> editor;
};

/** Botón. Todo su estado llega por funciones: no guarda copia de ningún parámetro. */
class Button final : public RackItem
{
public:
    Button (Shared&, juce::Rectangle<float> area, std::function<juce::String()> label, std::function<bool()> lit,
            std::function<void()> click, float px = 13.0f, juce::Colour litTint = {});
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    std::function<bool()> dimmed;
private:
    juce::Rectangle<float> area;
    std::function<juce::String()> label;  std::function<bool()> lit;  std::function<void()> click;
    float px;  juce::Colour tint;
    bool hover = false, down = false;  juce::String lastKey;
};

/** Botón grande de equipo con icono. */
class DeviceButton final : public RackItem
{
public:
    DeviceButton (Shared&, int device);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    std::function<void (int)> menu;      // clic derecho: IR propia
private:
    void icon (juce::Graphics&, float cx, float cy, juce::Colour ink, juce::Colour paper) const;
    int device;  juce::Rectangle<float> area;
    bool hover = false;  float lit = 0;  int lastKey = -1;
};

class Slide final : public RackItem
{
public:
    Slide (Shared&, const char* paramId, juce::Rectangle<float>);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseDown (const juce::MouseEvent&) override { ui.toggle (pid); }
private:
    const char* pid;  juce::Rectangle<float> area;  float pos = 0;  bool first = true;
};

/** Medidor vertical de LED con retención de pico. */
class LevelMeter final : public RackItem
{
public:
    LevelMeter (Shared&, bool input);
    void paint (juce::Graphics&) override;
    void tick (float) override;
private:
    static constexpr int segments = 52;
    const std::atomic<float>* source;  float x;  const char* name;
    float db[2] { -90, -90 }, hold[2] { -90, -90 }, wait[2] {};  int key[2] { -1, -1 }, keyHold[2] { -1, -1 };
};

/** Aviso de exportación: visible siempre, en las dos vistas. */
class SafetyBanner final : public RackItem
{
public:
    explicit SafetyBanner (Shared&);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> area { 388, 73, 256, 36 };
    float phase = 0;  int lastKey = -1;
};

class PresetBox final : public RackItem
{
public:
    explicit PresetBox (Shared&);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (juce::PopupMenu&)> addExtras;
private:
    juce::Rectangle<float> area { 657, 78, 209, 27 };
    juce::String last;
};
} // namespace street
