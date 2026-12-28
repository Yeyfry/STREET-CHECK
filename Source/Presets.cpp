#include "Presets.h"

namespace street
{
const std::vector<FactoryPreset>& factoryPresets()
{
    using N = AmbientNoise;
    static const std::vector<FactoryPreset> list {
        // nombre                  equipo   drive ruido  tipo         mono   auto-gain
        { "Default Checker",       car,     0,    0,     N::traffic,  false, true },
        { "Studio Reference",      studio,  0,    0,     N::room,     false, true },
        { "Car - Parked",          car,     0,    0,     N::traffic,  false, false },
        { "Car - Highway",         car,     0,    55,    N::traffic,  false, true },
        { "Car - Turned Up",       car,     8,    30,    N::traffic,  false, true },
        { "Phone - Quiet Room",    phone,   0,    12,    N::room,     false, true },
        { "Phone - On The Street", phone,   0,    45,    N::traffic,  true,  true },
        { "TV - Family Talking",   tv,      0,    38,    N::chat,     false, true },
        { "China Spk - Patio",     china,   4,    30,    N::chat,     false, true },
        { "China Spk - Max Volume",china,   12,   0,     N::chat,     false, true },
        { "Laptop - Cafe",         laptop,  0,    42,    N::chat,     false, true },
        { "Club - Main Floor",     club,    0,    0,     N::chat,     false, true },
        { "Club - Full House",     club,    4,    48,    N::chat,     false, true },
    };
    return list;
}

juce::File UserPresets::folder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("STREET CHECK").getChildFile ("Presets");
}

juce::Array<juce::File> UserPresets::list()
{
    auto files = folder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension);
    files.sort();
    return files;
}
} // namespace street
