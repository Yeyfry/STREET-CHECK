#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"

namespace street
{
/** Un preset de fábrica es una situación de escucha. Nunca toca tu EQ correctiva ni la vista A/B. */
struct FactoryPreset { const char* name; int device; float drive, noise; int noiseType; bool mono, autoGain; };
const std::vector<FactoryPreset>& factoryPresets();

/** Presets de usuario: un XML por archivo en la carpeta de datos de la aplicación. */
namespace UserPresets
{
    inline constexpr const char* extension = ".streetpreset";
    juce::File        folder();
    juce::Array<juce::File> list();
}
} // namespace street
