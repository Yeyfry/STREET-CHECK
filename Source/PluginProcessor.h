#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "Presets.h"

namespace street::id
{
inline constexpr const char *mode = "mode", *device = "device", *sim = "simulation", *drive = "drive", *noise = "noise", *noiseType = "noisetype",
                            *noiseMute = "noisemute", *width = "width", *mono = "mono", *autoGain = "autogain", *wet = "wetdry", *eqOn = "eqon",
                            *lufsTarget = "lufstarget", *tone = "tonetarget", *guard = "exportguard", *bypass = "bypass";
inline constexpr const char* eqHz[] { "eq1freq", "eq2freq", "eq3freq", "eq4freq", "eq5freq" };
inline constexpr const char* eqDb[] { "eq1gain", "eq2gain", "eq3gain", "eq4gain", "eq5gain" };
inline constexpr const char* eqQ[]  { "eq1q", "eq2q", "eq3q", "eq4q", "eq5q" };
}

class StreetCheckProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    StreetCheckProcessor();
    ~StreetCheckProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override                                       { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (street::id::bypass); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                             { return true; }
    const juce::String getName() const override                 { return "STREET CHECK"; }
    bool acceptsMidi() const override                           { return false; }
    bool producesMidi() const override                          { return false; }
    double getTailLengthSeconds() const override                { return 0.0; }
    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return "Default"; }
    void changeProgramName (int, const juce::String&) override  {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    street::Settings readSettings() const noexcept;
    float value (const char* paramId) const noexcept            { return apvts.getRawParameterValue (paramId)->load(); }
    /** Cambia un parámetro desde la GUI avisando al host (graba automatización). */
    void setFromGui (const char* paramId, float plainValue);

    void rememberForUndo();
    void undo();
    void redo();
    bool canUndo() const noexcept                               { return ! undoStack.empty(); }
    bool canRedo() const noexcept                               { return ! redoStack.empty(); }

    void applyFactoryPreset (int index);
    bool loadUserPreset (const juce::File&);
    bool saveUserPreset (const juce::File&);
    juce::String presetName { "Default Checker" };

    /** Ajusta las 5 bandas para acercar la mezcla al objetivo. Falso si aún no ha escuchado bastante. */
    bool matchToTarget();
    void flattenEq();

    // IR propias, una por equipo
    bool loadUserImpulse (int device, const juce::File&);
    void clearUserImpulse (int device);
    juce::String userImpulseName (int device) const             { return userFiles[(size_t) device].getFileNameWithoutExtension(); }
    /** Respuesta del equipo activo en dB, para la curva de la pantalla. */
    float deviceResponse (int point) const noexcept             { return shownResponse[(size_t) point].load (std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;
    street::Engine engine;
    double cpuLoad() const noexcept { return loadMeasurer.getLoadAsPercentage(); }
    float uiScale = 0.9f;                 // se guarda con la sesión

private:
    struct Snapshot { std::vector<float> values; juce::String name; };
    Snapshot takeSnapshot() const;
    void restore (const Snapshot&);
    void run (juce::AudioBuffer<float>&, bool forceBypass) noexcept;
    void updateImpulse (bool force);
    void timerCallback() override;

    std::vector<Snapshot> undoStack, redoStack;
    std::vector<std::atomic<float>*> raw;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    juce::SharedResourcePointer<street::ImpulseBank> bank;
    juce::CriticalSection impulseLock;    // solo mensajes / preparación: el audio nunca lo toca
    std::array<juce::File, street::kDevices> userFiles;
    std::array<street::ImpulsePtr, street::kDevices> userImpulses;
    std::array<std::atomic<float>, street::kPoints> shownResponse {};
    int loadedDevice = -1;  double loadedRate = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StreetCheckProcessor)
};
