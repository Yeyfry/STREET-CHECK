#pragma once
#include "Controls.h"

namespace street
{
/** Copia de los resultados del análisis para dibujar. La actualiza la ventana unas 12 veces por segundo. */
struct MixModel
{
    bool ready = false;
    int revision = 0;
    Curve pre {}, dev {}, eq {};            // espectro sin EQ, desviación con EQ, curva del EQ
    float match = 0, shortTerm = -100, integrated = -100, correlation = 1, side = 0, lowSide = 0;
    Judgement judgement;
    void tick (Shared&, float dt);
private:
    float wait = 0;  int lastTarget = -1;
};

/** Veredicto en palabras: qué pasa y qué hacer. */
struct Advice { juce::String problem, action; };
Advice describe (const Judgement&, int device);
juce::String hzText (float);

/** Pantalla del modo A: escena del equipo, su respuesta y el análisis de traducción. */
class SimulationScreen final : public RackItem
{
public:
    SimulationScreen (Shared&, MixModel&);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int)> menu;
private:
    void paintScene (juce::Graphics&);
    void paintAnalysis (juce::Graphics&);
    MixModel& mix;
    juce::Rectangle<float> scene { 272, 147, 800, 214 }, chip { 283, 156, 0, 17 };
    int device = -1, previous = -1;
    float blend = 1, live = 1, bass = 0, level = 0, ring = 0, wait = 0, phase = 0;
    Curve shown {}, heard {};
};

/** Pantalla del modo B: balance tonal y EQ de 5 bandas con nodos arrastrables. */
class TonalScreen final : public RackItem
{
public:
    TonalScreen (Shared&, MixModel&);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { if (drag < 0 && over >= 0) { over = -1; repaint(); } }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    Band band (int) const;
    juce::Point<float> node (int) const;
    int hit (juce::Point<float>, bool* mini = nullptr) const;
    static float xFor (float hz) { return plot().getX() + plot().getWidth() * hzToX (hz); }
    static float yFor (float db) { return 262.0f - db * 5.2f; }
    static juce::Rectangle<float> plot() { return { 294, 181, 756, 157 }; }
    static juce::Rectangle<float> targetChip() { return { 481, 155.5f, 112, 18 }; }
    static juce::Rectangle<float> bypassBox() { return { 846, 396, 76, 20 }; }
    static float miniX (int i) { return 336.0f + 102.0f * (float) i; }
    MixModel& mix;
    int over = -1, drag = -1;  bool miniDrag = false;
    juce::Point<float> from;  float startDb = 0, startHz = 0;
    juce::uint32 wheelTime = 0;  juce::String lastKey;
    std::array<juce::String, kBands> miniText;
};

/** Las cuatro tarjetas del modo B. */
class Cards final : public RackItem
{
public:
    Cards (Shared&, MixModel&);
    void paint (juce::Graphics&) override;
    void tick (float) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    static juce::Rectangle<float> card (int i) { return { 264.0f + 207.0f * (float) i, 449.5f, 195.0f, 111.5f }; }
    void lufs (juce::Graphics&);  void phase (juce::Graphics&);  void midSide (juce::Graphics&);  void tonal (juce::Graphics&);
    MixModel& mix;
    float corr = 1, side = 0, match = 0, low = 0;  juce::String lastKey;
};
} // namespace street
