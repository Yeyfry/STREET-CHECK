#include "Analyzer.h"

namespace street
{
using juce::jmax;  using juce::jmin;
static constexpr auto relaxed = std::memory_order_relaxed;

Analyzer::Analyzer() : juce::Thread ("Street Check analysis") { for (auto& r : ring) r.assign (fifoSize, 0.0f); }
Analyzer::~Analyzer() { running = false; stopThread (2000); }

void Analyzer::prepare (double r) { rate = r; dirty = true; }

void Analyzer::open()
{
    if (users++ > 0) return;
    dirty = true;
    startThread (juce::Thread::Priority::low);
    running = true;
}
void Analyzer::close()
{
    if (--users > 0) return;
    users = 0;
    running = false;
    stopThread (2000);
}

void Analyzer::push (const float* a, const float* b, const float* c, const float* d, int n) noexcept
{
    if (fifo.getFreeSpace() < n) return;                    // si el análisis se atrasa se pierde un trozo, nunca se espera
    const auto s = fifo.write (n);
    const float* in[4] { a, b, c, d };
    for (size_t i = 0; i < 4; ++i)
    {
        std::copy_n (in[i], s.blockSize1, ring[i].data() + s.startIndex1);
        std::copy_n (in[i] + s.blockSize1, s.blockSize2, ring[i].data() + s.startIndex2);
    }
}

void Analyzer::clear()
{
    sr = rate.load();
    order = sr > 70000.0 ? (sr > 140000.0 ? 15 : 14) : 13;  size = 1 << order;
    fft = std::make_unique<juce::dsp::FFT> (order);
    window.resize ((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
    histL.assign ((size_t) size, 0);  histR.assign ((size_t) size, 0);  work.assign ((size_t) size * 2, 0);
    power.assign ((size_t) size / 2 + 1, 0.0);
    weight = heard = 0;  fill = pos = 0;

    // Ponderación K (ITU-R BS.1770) para cualquier frecuencia de muestreo
    {
        const double K = std::tan (juce::MathConstants<double>::pi * 1681.974450955533 / sr), Q = 0.7071752369554196, Vh = std::pow (10.0, 3.999843853973347 / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1.0 + K / Q + K * K;
        shelf = {};  shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;  shelf.b1 = 2 * (K * K - Vh) / a0;  shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;  shelf.a1 = 2 * (K * K - 1) / a0;  shelf.a2 = (1 - K / Q + K * K) / a0;
    }
    {
        const double K = std::tan (juce::MathConstants<double>::pi * 38.13547087602444 / sr), Q = 0.5003270373238773, a0 = 1.0 + K / Q + K * K;
        highpass = {};  highpass.b0 = 1;  highpass.b1 = -2;  highpass.b2 = 1;  highpass.a1 = 2 * (K * K - 1) / a0;  highpass.a2 = (1 - K / Q + K * K) / a0;
    }
    blockSum = 0;  blockCount = 0;  last.fill (0);  lastPos = lastFill = 0;  histogram.fill (0);  hits.fill (0);
    eLL = eRR = eLR = eM = eS = lowM = lowS = lpM = lpS = lpM2 = lpS2 = 0;
    seconds = 0;  shortTerm = -100;  integrated = -100;  correlation = 1;  side = 0;  lowSide = 0;
}

void Analyzer::run()
{
    std::vector<float> tmp[4];
    for (auto& t : tmp) t.resize (4096);
    while (! threadShouldExit())
    {
        if (dirty.exchange (false)) { clear(); fifo.finishedRead (fifo.getNumReady()); }
        if (restart.exchange (false)) { histogram.fill (0); hits.fill (0); integrated = -100; }
        const int n = jmin (4096, fifo.getNumReady());
        if (n < 256) { wait (12); continue; }
        const auto s = fifo.read (n);
        for (size_t i = 0; i < 4; ++i)
        {
            std::copy_n (ring[i].data() + s.startIndex1, s.blockSize1, tmp[i].data());
            std::copy_n (ring[i].data() + s.startIndex2, s.blockSize2, tmp[i].data() + s.blockSize1);
        }
        const float* ch[4] { tmp[0].data(), tmp[1].data(), tmp[2].data(), tmp[3].data() };
        consume (ch, n);
    }
}

void Analyzer::consume (const float* const* ch, int n)
{
    const bool all = detailed.load (relaxed);
    const int mask = size - 1, hop = size / 2;
    const double kLow = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 150.0 / sr);
    double ll = 0, rr = 0, lr = 0, lm = 0, ls = 0;
    const int block = (int) (sr * 0.1);
    for (int i = 0; i < n; ++i)
    {
        histL[(size_t) pos] = ch[0][i];  histR[(size_t) pos] = ch[1][i];  pos = (pos + 1) & mask;
        if (++fill >= size) { fill = size - hop; frame(); }

        const double l = ch[2][i], r = ch[3][i];
        const double kl = highpass.run (0, shelf.run (0, l)), kr = highpass.run (1, shelf.run (1, r));
        blockSum += kl * kl + kr * kr;
        if (++blockCount >= block) loudnessBlock();

        ll += l * l;  rr += r * r;  lr += l * r;
        const double m = 0.5 * (l + r), s = 0.5 * (l - r);
        lpM += kLow * (m - lpM);  lpM2 += kLow * (lpM - lpM2);  lpS += kLow * (s - lpS);  lpS2 += kLow * (lpS - lpS2);
        lm += lpM2 * lpM2;  ls += lpS2 * lpS2;
    }
    // fase y Mid/Side: medias móviles de ~0.4 s y ~1.5 s
    const double kf = std::exp (-(double) n / (sr * 0.4)), ks = std::exp (-(double) n / (sr * 1.5));
    eLL = eLL * kf + ll;  eRR = eRR * kf + rr;  eLR = eLR * kf + lr;
    eM = eM * ks + 0.25 * (ll + rr + 2 * lr);  eS = eS * ks + 0.25 * (ll + rr - 2 * lr);  lowM = lowM * ks + lm;  lowS = lowS * ks + ls;
    if (all) { const double d = std::sqrt (eLL * eRR); correlation.store (d > 1.0e-9 ? (float) juce::jlimit (-1.0, 1.0, eLR / d) : (eLL + eRR > 1.0e-9 ? 0.0f : 1.0f), relaxed); }
    side.store (eM + eS > 1.0e-9 ? (float) (100.0 * eS / (eM + eS)) : 0.0f, relaxed);
    lowSide.store (lowM + lowS > 1.0e-9 ? (float) (100.0 * lowS / (lowM + lowS)) : 0.0f, relaxed);
}

void Analyzer::frame()
{
    // Una FFT compleja para los dos canales: L en la parte real, R en la imaginaria
    std::vector<juce::dsp::Complex<float>> in ((size_t) size), out ((size_t) size);
    double energy = 0;
    for (int i = 0; i < size; ++i)
    {
        const auto k = (size_t) ((pos + i) & (size - 1));
        in[(size_t) i] = { histL[k] * window[(size_t) i], histR[k] * window[(size_t) i] };
        energy += (double) histL[k] * histL[k] + (double) histR[k] * histR[k];
    }
    if (energy / size < 1.0e-6) return;                     // pausa o silencio: no ensucia el promedio
    fft->perform (in.data(), out.data(), false);
    const double hopSec = 0.5 * size / sr;
    heard += hopSec;
    const double keep = std::exp (-hopSec / 9.0);           // memoria de unos 9 s: balance, no transitorios
    weight = weight * keep + 1.0;
    for (int i = 0; i <= size / 2; ++i)
    {
        const auto a = out[(size_t) i], b = std::conj (out[(size_t) ((size - i) & (size - 1))]);
        const auto L = 0.5f * (a + b), R = juce::dsp::Complex<float> (0, -0.5f) * (a - b);
        power[(size_t) i] = power[(size_t) i] * keep + (double) (std::norm (L) + std::norm (R));
    }
    const double hz = sr / size, half = std::pow (2.0, 1.0 / 6.0), norm = 4.0 / ((double) size * size * weight * 0.375 * 4.0);
    for (int p = 0; p < kPoints; ++p)
    {
        const double f = pointHz (p), lo = f / half / hz, hi = juce::jmin (f * half / hz, (double) size / 2 - 1.0);
        double s = 0;
        for (int i = (int) lo; i <= (int) hi + 1 && i <= size / 2; ++i) s += power[(size_t) i] * juce::jlimit (0.0, 1.0, juce::jmin (i + 0.5, hi) - juce::jmax (i - 0.5, lo));
        spectrum[(size_t) p].store ((float) (10.0 * std::log10 (s * norm + 1.0e-12)), relaxed);
    }
    seconds.store ((float) heard, relaxed);
}

void Analyzer::loudnessBlock()
{
    last[(size_t) lastPos] = blockSum / blockCount;  lastPos = (lastPos + 1) % 30;  lastFill = jmin (30, lastFill + 1);
    blockSum = 0;  blockCount = 0;
    auto mean = [&] (int count) { double s = 0; for (int i = 1; i <= count; ++i) s += last[(size_t) ((lastPos - i + 30) % 30)]; return s / count; };
    auto lufs = [] (double p) { return p > 1.0e-10 ? -0.691 + 10.0 * std::log10 (p) : -100.0; };
    if (lastFill >= 4) shortTerm.store ((float) lufs (mean (lastFill)), relaxed);
    if (lastFill < 4) return;
    const double p = mean (4), db = lufs (p);                // bloques de 400 ms con 75 % de solape
    if (db < -70.0) return;
    const auto bin = (size_t) juce::jlimit (0, 1199, (int) ((db + 70.0) * 10.0) );
    histogram[bin] += p;  ++hits[bin];
    double s = 0; double c = 0;
    for (size_t i = 0; i < hits.size(); ++i) { s += histogram[i]; c += hits[i]; }
    const double gate = lufs (s / c) - 10.0;
    s = c = 0;
    for (size_t i = (size_t) jmax (0, (int) std::ceil ((gate + 70.0) * 10.0)); i < hits.size(); ++i) { s += histogram[i]; c += hits[i]; }
    if (c > 0) integrated.store ((float) lufs (s / c), relaxed);
}
} // namespace street
