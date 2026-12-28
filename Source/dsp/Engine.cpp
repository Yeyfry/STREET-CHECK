#include "Engine.h"

namespace street
{
using juce::jmin;  using juce::jmax;
static float lin (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

Engine::Engine() : convL (juce::dsp::Convolution::NonUniform { 512 }, queue), convR (juce::dsp::Convolution::NonUniform { 512 }, queue) {}

void Engine::setImpulse (int device, ImpulsePtr ir, bool user)
{
    if (ir != nullptr && (device != studio || user))
    {
        auto load = [&] (juce::dsp::Convolution& c, const juce::AudioBuffer<float>& b)
        { c.loadImpulseResponse (juce::AudioBuffer<float> (b), ir->sampleRate, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no); };
        load (convL, ir->fromLeft);  load (convR, ir->fromRight);
    }
    userIr = user;
    activeDevice = device;
}

void Engine::prepare (double rate, int block, int ch, const Settings& s)
{
    sr = rate;  maxN = juce::jlimit (16, 4096, block);  channels = jmax (1, ch);
    scratch.setSize (13, maxN);  scratch.clear();
    const juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxN, 2 };
    convL.prepare (spec);  convR.prepare (spec);
    ambient.prepare (sr);
    analyzer.prepare (sr);
    for (auto* v : { &drive, &width, &wet, &comp, &noiseGain, &level }) v->reset (sr, 0.03);
    for (auto* v : { &sim, &deviceMix }) v->reset (sr, (double) fadeSeconds);
    const bool on = simulating (s);
    const auto& d = driver (s.device);
    drive.setCurrentAndTargetValue (lin (s.driveDb));
    width.setCurrentAndTargetValue (s.mono ? 0.0f : s.width * 0.01f);
    wet.setCurrentAndTargetValue (s.bypass ? 0.0f : s.wet * 0.01f);
    sim.setCurrentAndTargetValue (on ? 1.0f : 0.0f);
    comp.setCurrentAndTargetValue (s.autoGain ? lin (-s.driveDb - eqCompensationDb (s)) : 1.0f);
    level.setCurrentAndTargetValue (s.autoGain ? 1.0f : lin (d.levelDb));
    noiseGain.setCurrentAndTargetValue (0.0f);
    deviceMix.setCurrentAndTargetValue (s.device == studio ? 0.0f : 1.0f);
    lowHz = d.lowHz;  lowMax = d.lowMax;  limDb = d.limitDb;  limRatio = d.ratio;
    for (size_t i = 0; i < kBands; ++i) { eq[i] = {}; eq[i].now = s.eq[i]; if (! s.eqOn) eq[i].now.db = 0; }
    reset();
}

void Engine::reset() noexcept
{
    convL.reset();  convR.reset();  ambient.reset();
    envelope = 0;  simWasIdle = true;
    for (int c = 0; c < 2; ++c) { ic1[c] = ic2[c] = 0; for (auto& b : eq) b.ic1[c] = b.ic2[c] = 0; }
}

/** Cambio de volumen que produce el EQ con música típica: AUTO-GAIN lo descuenta. */
float Engine::eqCompensationDb (const Settings& s) noexcept
{
    bool same = eqCompOn == s.eqOn;
    for (size_t i = 0; i < kBands && same; ++i) same = juce::exactlyEqual (s.eq[i].hz, eqCompFor[i].hz) && juce::exactlyEqual (s.eq[i].db, eqCompFor[i].db) && juce::exactlyEqual (s.eq[i].q, eqCompFor[i].q);
    if (same) return eqComp;
    eqCompFor = s.eq;  eqCompOn = s.eqOn;
    bool flat = ! s.eqOn;
    if (! flat) { flat = true; for (auto& b : s.eq) flat = flat && std::abs (b.db) < 0.01f; }
    if (flat) return eqComp = 0.0f;
    double num = 0, den = 0;
    for (int i = 0; i < kPoints; i += 3)
    {
        const float f = pointHz (i), k = f * f / (f * f + 1444.0f) * (f > 1500.0f ? 2.2f : 1.0f), w = std::pow (10.0f, targetDb (0, f) * 0.1f) * k;
        num += w * std::pow (10.0f, eqDb (s.eq, f, sr) * 0.1f);  den += w;
    }
    return eqComp = (float) (10.0 * std::log10 (num / den));
}

void Engine::process (juce::AudioBuffer<float>& b, const Settings& s) noexcept
{
    const int total = b.getNumSamples();
    auto* L = b.getWritePointer (0);
    auto* R = b.getNumChannels() > 1 ? b.getWritePointer (1) : nullptr;
    peakIn = peakOut = {};
    for (int p = 0; p < total; p += maxN)
    {
        const int n = jmin (maxN, total - p);
        if (R != nullptr) chunk (L + p, R + p, n, s);
        else { auto* r = scratch.getWritePointer (12);  std::copy_n (L + p, n, r);  chunk (L + p, r, n, s); }
    }
    for (size_t c = 0; c < 2; ++c) { meters.in[c].store (peakIn[c], std::memory_order_relaxed);  meters.out[c].store (peakOut[c], std::memory_order_relaxed); }
}

void Engine::runEq (float* L, float* R, int n, const Settings& s) noexcept
{
    constexpr int step = 16;
    const float k = 1.0f - std::exp (-(float) step / (0.018f * (float) sr));
    for (int p = 0; p < n; p += step)
    {
        const int m = jmin (step, n - p);
        for (int i = 0; i < kBands; ++i)
        {
            auto& b = eq[(size_t) i];
            const auto& t = s.eq[(size_t) i];
            const float want = s.eqOn ? t.db : 0.0f;
            if (std::abs (want) < 0.004f && std::abs (b.now.db) < 0.0004f)       // banda plana: no gasta CPU
            {
                if (b.active) { b.active = false; for (int c = 0; c < 2; ++c) b.ic1[c] = b.ic2[c] = 0; }
                b.now.hz = t.hz;  b.now.q = t.q;  b.now.db = 0;
                continue;
            }
            const bool moving = std::abs (b.now.db - want) > 1.0e-5f || std::abs (b.now.hz / t.hz - 1.0f) > 1.0e-5f || std::abs (b.now.q - t.q) > 1.0e-5f;
            if (! b.active) b.from = b.c = makeBand (i, b.now, sr);
            else            b.from = b.c;
            if (moving || ! b.active)
            {
                b.now.db += k * (want - b.now.db);  b.now.hz *= std::pow (t.hz / b.now.hz, k);  b.now.q += k * (t.q - b.now.q);
                b.c = makeBand (i, b.now, sr);  b.active = true;
            }
            const auto c = b.c, o = b.from;
            float* ch[2] { L + p, R + p };
            if (moving)                                      // mientras se mueve, los coeficientes cambian muestra a muestra
            {
                const float inc = 1.0f / (float) m;
                for (int q = 0; q < 2; ++q)
                {
                    float a = b.ic1[q], e = b.ic2[q], u = 0;
                    for (int x = 0; x < m; ++x)
                    {
                        u += inc;
                        auto mix = [u] (float y, float z) { return y + u * (z - y); };
                        const float a1 = mix (o.a1, c.a1), a2 = mix (o.a2, c.a2), a3 = mix (o.a3, c.a3);
                        const float v0 = ch[q][x], v3 = v0 - e, v1 = a1 * a + a2 * v3, v2 = e + a2 * a + a3 * v3;
                        a = 2.0f * v1 - a;  e = 2.0f * v2 - e;
                        ch[q][x] = mix (o.m0, c.m0) * v0 + mix (o.m1, c.m1) * v1 + mix (o.m2, c.m2) * v2;
                    }
                    b.ic1[q] = a;  b.ic2[q] = e;
                }
                continue;
            }
            for (int q = 0; q < 2; ++q)
            {
                float a = b.ic1[q], e = b.ic2[q];
                for (int x = 0; x < m; ++x)
                {
                    const float v0 = ch[q][x], v3 = v0 - e, v1 = c.a1 * a + c.a2 * v3, v2 = e + c.a2 * a + c.a3 * v3;
                    a = 2.0f * v1 - a;  e = 2.0f * v2 - e;
                    ch[q][x] = c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
                }
                b.ic1[q] = a;  b.ic2[q] = e;
            }
        }
    }
}

void Engine::runSimulation (const float* L, const float* R, int n, const Settings& s) noexcept
{
    auto* sl = scratch.getWritePointer (4);  auto* srr = scratch.getWritePointer (5);
    std::copy_n (L, n, sl);  std::copy_n (R, n, srr);
    const int device = activeDevice.load (std::memory_order_acquire);
    const bool shaped = device > studio || (device == studio && userIr.load());
    const auto& d = driver (device);
    if (simWasIdle) { convL.reset(); convR.reset(); ambient.reset(); envelope = 0; ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; simWasIdle = false; deviceMix.setCurrentAndTargetValue (shaped ? 1.0f : 0.0f); }
    deviceMix.setTargetValue (shaped ? 1.0f : 0.0f);

    if (deviceMix.isSmoothing() || deviceMix.getTargetValue() > 0.0f)
    {
        // 1) Altavoz: recorrido limitado del cono en graves y protección del amplificador
        const float k = 1.0f - std::exp (-(float) n / (0.02f * (float) sr));
        lowHz *= std::pow (d.lowHz / lowHz, k);  lowMax += k * (d.lowMax - lowMax);  limDb += k * (d.limitDb - limDb);  limRatio += k * (d.ratio - limRatio);
        const float g = std::tan (juce::MathConstants<float>::pi * jmin (lowHz, (float) sr * 0.4f) / (float) sr), q = 1.41421f, a1 = 1.0f / (1.0f + g * (g + q)), a2 = g * a1, a3 = g * a2;
        const float thr = lin (limDb), att = 1.0f - std::exp (-1.0f / (0.0015f * (float) sr)), rel = 1.0f - std::exp (-1.0f / (0.14f * (float) sr)), slope = 1.0f - 1.0f / jmax (1.0f, limRatio);
        auto* al = scratch.getWritePointer (6);  auto* br = scratch.getWritePointer (8);
        float deepest = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float x[2] { sl[i], srr[i] };
            for (int c = 0; c < 2; ++c)
            {
                const float v3 = x[c] - ic2[c], v1 = a1 * ic1[c] + a2 * v3, v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                ic1[c] = 2.0f * v1 - ic1[c];  ic2[c] = 2.0f * v2 - ic2[c];
                x[c] += lowMax * std::tanh (v2 / lowMax) - v2;
            }
            const float pk = jmax (std::abs (x[0]), std::abs (x[1]));
            envelope += (pk > envelope ? att : rel) * (pk - envelope);
            const float gr = envelope > thr && slope > 0.0f ? std::pow (thr / envelope, slope) : 1.0f;
            deepest = jmin (deepest, gr);
            al[i] = x[0] * gr;  br[i] = x[1] * gr;
        }
        meters.limiter.store (1.0f - deepest, std::memory_order_relaxed);
        std::copy_n (al, n, scratch.getWritePointer (7));  std::copy_n (br, n, scratch.getWritePointer (9));

        // 2) Convolución estéreo real: cada altavoz llega a los dos oídos
        for (int i = 0; i < 2; ++i)
        {
            float* ch[2] { scratch.getWritePointer (6 + 2 * i), scratch.getWritePointer (7 + 2 * i) };
            juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
            (i == 0 ? convL : convR).process (juce::dsp::ProcessContextReplacing<float> (blk));
        }
        const float *ll = scratch.getReadPointer (6), *lr = scratch.getReadPointer (7), *rl = scratch.getReadPointer (8), *rr = scratch.getReadPointer (9);
        for (int i = 0; i < n; ++i)
        {
            const float m = deviceMix.getNextValue();
            sl[i]  += m * (ll[i] + rl[i] - sl[i]);
            srr[i] += m * (lr[i] + rr[i] - srr[i]);
        }
    }

    // 3) Ruido ambiente
    const float target = s.noiseMute || s.noise < 0.05f ? 0.0f : lin (-37.0f + 39.0f * std::pow (s.noise * 0.01f, 0.75f));
    noiseGain.setTargetValue (target);
    level.setTargetValue (s.autoGain ? 1.0f : lin (d.levelDb));
    const bool noisy = noiseGain.isSmoothing() || target > 0.0f;
    float pk = 0;
    if (noisy)
    {
        auto* nl = scratch.getWritePointer (10);  auto* nr = scratch.getWritePointer (11);
        ambient.render (nl, nr, n, juce::jlimit (0, 2, s.noiseType), d);
        for (int i = 0; i < n; ++i)
        {
            const float g = noiseGain.getNextValue();
            nl[i] *= g;  nr[i] *= g;  pk = jmax (pk, std::abs (nl[i]), std::abs (nr[i]));
        }
    }
    else { juce::FloatVectorOperations::clear (scratch.getWritePointer (10), n); juce::FloatVectorOperations::clear (scratch.getWritePointer (11), n); }
    if (level.isSmoothing() || ! juce::exactlyEqual (level.getTargetValue(), 1.0f))
        for (int i = 0; i < n; ++i) { const float v = level.getNextValue(); sl[i] *= v; srr[i] *= v; }
    meters.noise.store (pk, std::memory_order_relaxed);
}

void Engine::chunk (float* L, float* R, int n, const Settings& s) noexcept
{
    drive.setTargetValue (lin (s.driveDb));
    width.setTargetValue (s.mono ? 0.0f : s.width * 0.01f);
    wet.setTargetValue (s.bypass ? 0.0f : s.wet * 0.01f);
    comp.setTargetValue (s.autoGain ? lin (-s.driveDb - eqCompensationDb (s)) : 1.0f);
    const bool on = simulating (s);
    sim.setTargetValue (on ? 1.0f : 0.0f);

    auto* dl = scratch.getWritePointer (0);  auto* dr = scratch.getWritePointer (1);
    std::copy_n (L, n, dl);  std::copy_n (R, n, dr);
    for (int i = 0; i < n; ++i) { peakIn[0] = jmax (peakIn[0], std::abs (L[i]));  peakIn[1] = jmax (peakIn[1], std::abs (R[i])); }

    auto constant = [] (const Smooth& v, float x) { return ! v.isSmoothing() && juce::exactlyEqual (v.getTargetValue(), x); };
    const bool out = constant (wet, 0.0f);                  // BYPASS o 100 % seco: la entrada sale intacta, sin procesar nada
    const bool listen = analyzer.wantsAudio();
    if (out && ! listen) { for (auto* v : { &drive, &width, &comp }) v->setCurrentAndTargetValue (v->getTargetValue()); sim.setCurrentAndTargetValue (sim.getTargetValue()); simWasIdle = true; for (auto& b : eq) { b.active = false; b.now.db = 0; b.ic1[0] = b.ic1[1] = b.ic2[0] = b.ic2[1] = 0; } }
    else
    {
        if (! constant (drive, 1.0f)) for (int i = 0; i < n; ++i) { const float g = drive.getNextValue(); L[i] *= g; R[i] *= g; }
        auto* pl = scratch.getWritePointer (2);  auto* pr = scratch.getWritePointer (3);
        if (listen) { std::copy_n (L, n, pl);  std::copy_n (R, n, pr); }
        runEq (L, R, n, s);
        if (! constant (width, 1.0f))
            for (int i = 0; i < n; ++i) { const float w = width.getNextValue(), m = 0.5f * (L[i] + R[i]), d = 0.5f * (L[i] - R[i]) * w; L[i] = m + d; R[i] = m - d; }

        const bool simNow = sim.isSmoothing() || on;
        if (simNow) runSimulation (L, R, n, s);
        else { simWasIdle = true; meters.noise.store (0, std::memory_order_relaxed); meters.limiter.store (0, std::memory_order_relaxed); }

        auto* cl = scratch.getWritePointer (6);  auto* cr = scratch.getWritePointer (7);
        const auto *sl = scratch.getReadPointer (4), *srr = scratch.getReadPointer (5), *nl = scratch.getReadPointer (10), *nr = scratch.getReadPointer (11);
        const bool unity = constant (comp, 1.0f), full = constant (wet, 1.0f);
        if (simNow || ! unity || ! full || listen)
            for (int i = 0; i < n; ++i)
            {
                const float g = comp.getNextValue(), m = sim.getNextValue(), w = wet.getNextValue();
                const float a = L[i] * g, b = R[i] * g;                 // salida limpia: es lo que se mide
                cl[i] = a;  cr[i] = b;
                const float x = simNow ? a + m * (sl[i] * g + nl[i] - a) : a, y = simNow ? b + m * (srr[i] * g + nr[i] - b) : b;
                L[i] = full ? x : dl[i] + w * (x - dl[i]);
                R[i] = full ? y : dr[i] + w * (y - dr[i]);
            }
        if (listen) analyzer.push (pl, pr, cl, cr, n);
        meters.sim.store (sim.getCurrentValue(), std::memory_order_relaxed);
    }
    if (out) { std::copy_n (dl, n, L);  std::copy_n (dr, n, R);  meters.sim.store (0, std::memory_order_relaxed); }
    for (int i = 0; i < n; ++i) { peakOut[0] = jmax (peakOut[0], std::abs (L[i]));  peakOut[1] = jmax (peakOut[1], std::abs (R[i])); }
}
} // namespace street
