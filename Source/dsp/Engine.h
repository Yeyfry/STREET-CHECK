#pragma once
#include "AmbientNoise.h"
#include "Analyzer.h"

namespace street
{
struct Settings
{
    float driveDb = 0;
    float noise = 0;            // 0..100
    int   noiseType = 0;
    bool  noiseMute = false;
    float width = 100;          // 0 = mono, 100 = igual, 200 = doble de ancho
    bool  mono = false, autoGain = true;
    float wet = 100;
    bool  modeB = false;
    int   device = car;
    bool  simulation = true;    // false = SIM BYPASS
    bool  bypass = false;
    bool  exportGuard = true, offline = false;
    bool  eqOn = true;
    Bands eq {};
};

/*  Cadena:  entrada > Drive > EQ > Ancho/Mono > [ equipo + ruido ambiente ] > compensación > Wet/Dry > Bypass
    El bloque entre corchetes es la simulación: entra y sale siempre con un fundido corto, y cuando está fuera no se calcula. */
class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int maxBlock, int channels, const Settings&);
    void reset() noexcept;
    void process (juce::AudioBuffer<float>&, const Settings&) noexcept;

    /** Hilo de mensajes: cambia la respuesta del equipo. La convolución funde sola entre la vieja y la nueva. */
    void setImpulse (int device, ImpulsePtr, bool userImpulse);
    int  loadedDevice() const noexcept { return activeDevice.load(); }
    /** ¿La simulación altera el sonido con estos ajustes? (la usan el motor y el aviso de exportación) */
    static bool simulating (const Settings& s) noexcept { return ! s.modeB && s.simulation && ! s.bypass && ! (s.offline && s.exportGuard); }

    struct Meters { std::atomic<float> in[2] {}, out[2] {}, sim { 0 }, noise { 0 }, limiter { 0 }; } meters;
    Analyzer analyzer;

    static constexpr float fadeSeconds = 0.030f;            // A/B, SIM BYPASS y BYPASS

private:
    using Smooth = juce::SmoothedValue<float>;
    void chunk (float* L, float* R, int n, const Settings&) noexcept;
    void runEq (float* L, float* R, int n, const Settings&) noexcept;
    void runSimulation (const float* L, const float* R, int n, const Settings&) noexcept;
    float eqCompensationDb (const Settings&) noexcept;

    double sr = 48000;  int maxN = 512, channels = 2;
    Smooth drive, width, wet, sim, comp, noiseGain, deviceMix, level;

    // EQ
    struct BandState { Band now; SvfCoef c, from; float ic1[2] {}, ic2[2] {}; bool active = false; };
    std::array<BandState, kBands> eq;
    float eqComp = 0;  Bands eqCompFor {};  bool eqCompOn = false;

    // Equipo
    juce::dsp::ConvolutionMessageQueue queue;
    juce::dsp::Convolution convL, convR;
    std::atomic<int> activeDevice { -1 };  std::atomic<bool> userIr { false };
    float lowHz = 100, lowMax = 1, limDb = 0, limRatio = 1, envelope = 0, ic1[2] {}, ic2[2] {};
    bool simWasIdle = true;
    AmbientNoise ambient;

    juce::AudioBuffer<float> scratch;                       // 0-1 seco, 2-3 pre-EQ, 4-5 simulación, 6-7 desde L, 8-9 desde R, 10-11 ruido, 12 derecho cuando la pista es mono
    std::array<float, 2> peakIn {}, peakOut {};
};
} // namespace street
