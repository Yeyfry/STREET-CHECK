#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "../dsp/Tone.h"

/*  Interfaz de STREET CHECK. Esta carpeta solo dibuja: lee parámetros y resultados atómicos, nunca toca el audio.
    Usa las coordenadas de las imágenes de diseño; la ventana es un recorte de W x H que empieza en (OX, OY).
    Las dos vistas comparten chasis, así que el cambio A/B es instantáneo.                                          */
namespace street
{
namespace col
{
using juce::Colour;
const Colour text { 0xffe9e6ea }, dim { 0xffaab0b8 }, faint { 0xff737c86 }, pink { 0xffff6aa2 }, soft { 0xffffb3cd }, hot { 0xffff3f8c },
             green { 0xff52e08a }, red { 0xffff4b45 }, amber { 0xffffb547 }, ink { 0xff4a1229 }, panel { 0xff1d242c }, edge { 0xff4b5561 }, field { 0xff14191f };
}

class Skin
{
public:
    static constexpr int W = 1128, H = 665, OX = 108, OY = 45;
    enum Weight { regular, medium, bold };
    Skin();
    void prepare (float physicalScale);
    const juce::Image& background (int mode) const noexcept { return fitted[(size_t) (mode == 1 ? 1 : 0)]; }
    /** Escena del equipo ya escalada al tamaño físico de la ventana. */
    const juce::Image& scene (int device);

    juce::Font font (float px, Weight = regular) const;
    float width (const juce::String&, float px, Weight = regular) const;
    void text (juce::Graphics&, const juce::String&, float x, float y, float px, juce::Colour,
               juce::Justification = juce::Justification::centred, Weight = regular) const;
    /** Texto en tramos de color; devuelve la x final. */
    float run (juce::Graphics&, float x, float y, float px, std::initializer_list<std::tuple<juce::String, juce::Colour, Weight>>) const;

    static void button (juce::Graphics&, juce::Rectangle<float>, bool lit, bool hover, bool down, juce::Colour tint = {});
    static void glow (juce::Graphics&, const juce::Path&, juce::Colour, float width, float strength = 1.0f);

private:
    std::array<juce::Image, 2> original, fitted;
    std::array<juce::Image, kDevices> scenes;
    std::array<juce::Typeface::Ptr, 3> faces;
    float scale = 0.0f;
};

inline float approach (float v, float to, float dt, float rate) noexcept
{
    return std::abs (to - v) < 0.002f ? to : v + (to - v) * juce::jmin (1.0f, dt * rate);
}
inline juce::Colour fade (juce::Colour c, float k) { return c.withMultipliedAlpha (k); }
} // namespace street
