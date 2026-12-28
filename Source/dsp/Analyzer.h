#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Tone.h"

/*  Análisis fuera del hilo de audio.
      audio  --(FIFO sin bloqueos)-->  hilo de análisis  --(atómicos)-->  interfaz
    El hilo solo existe mientras la ventana está abierta; con la ventana cerrada el audio ni siquiera escribe en la FIFO. */
namespace street
{
class Analyzer : private juce::Thread
{
public:
    Analyzer();
    ~Analyzer() override;

    void prepare (double sampleRate);
    void open();                                  // la interfaz se abre
    void close();                                 // la interfaz se cierra
    bool wantsAudio() const noexcept              { return running.load (std::memory_order_relaxed); }
    void resetIntegrated() noexcept               { restart.store (true, std::memory_order_relaxed); }
    /** Vista visible: en el modo A no se calculan los medidores que solo enseña el modo B. */
    void setDetailed (bool b) noexcept            { detailed.store (b, std::memory_order_relaxed); }

    /** Hilo de audio. pre = antes del EQ (balance tonal), post = salida limpia (LUFS, fase, M/S). */
    void push (const float* preL, const float* preR, const float* postL, const float* postR, int n) noexcept;

    // Resultados: los lee la interfaz sin bloquear a nadie
    std::array<std::atomic<float>, kPoints> spectrum {};             // tercios de octava, dB, sin EQ
    std::atomic<float> seconds { 0 }, shortTerm { -100 }, integrated { -100 }, correlation { 1 },
                       side { 0 }, lowSide { 0 };
    bool ready() const noexcept                   { return seconds.load (std::memory_order_relaxed) > 2.5f; }

private:
    void run() override;
    void consume (const float* const* ch, int n);
    void frame();
    void loudnessBlock();
    void clear();

    static constexpr int fifoSize = 1 << 16;
    juce::AbstractFifo fifo { fifoSize };
    std::array<std::vector<float>, 4> ring;
    std::atomic<bool> running { false }, restart { false }, detailed { true }, dirty { true };
    std::atomic<double> rate { 48000.0 };
    int users = 0;

    // Todo lo que sigue pertenece al hilo de análisis
    double sr = 0;
    int order = 0, size = 0, fill = 0, pos = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, histL, histR, work;
    std::vector<double> power;
    double weight = 0, heard = 0;
    struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {}; double run (int c, double x) noexcept { const double y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; } };
    Biquad shelf, highpass;
    double blockSum = 0;  int blockCount = 0;
    std::array<double, 30> last {};  int lastPos = 0, lastFill = 0;
    std::array<double, 1200> histogram {};  std::array<juce::uint32, 1200> hits {};
    double eLL = 0, eRR = 0, eLR = 0, eM = 0, eS = 0, lowM = 0, lowS = 0, lpM = 0, lpS = 0, lpM2 = 0, lpS2 = 0;
};
} // namespace street
