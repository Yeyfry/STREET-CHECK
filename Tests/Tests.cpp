/*  Pruebas de STREET CHECK. Uso:  StreetCheckTests [carpeta_para_capturas]  */
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <new>
#include <thread>

// Cuenta reservas de memoria hechas mientras el "hilo de audio" procesa: deben ser cero.
static thread_local bool watching = false;
static std::atomic<int> allocations { 0 };
void* operator new (std::size_t n)            { if (watching) ++allocations; if (auto* p = std::malloc (n == 0 ? 1 : n)) return p; throw std::bad_alloc(); }
void  operator delete (void* p) noexcept      { std::free (p); }
void  operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace juce;
namespace id = street::id;
namespace
{
int failures = 0;
void check (bool ok, const String& what, const String& detail = {})
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << (detail.isNotEmpty() ? "  [" + detail + "]" : String()) << std::endl;
    if (! ok) ++failures;
}
constexpr double SR = 48000.0;
using Buf = AudioBuffer<float>;
using street::Settings;  using street::Engine;
double dB (double a) { return 20.0 * std::log10 (jmax (a, 1.0e-12)); }

Buf sine (double hz, float amp, int n, double sr = SR)
{
    Buf b (2, n);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, amp * (float) std::sin (MathConstants<double>::twoPi * hz * i / sr));
    return b;
}
/** Bucle con pegada: bombo, caja, hats, bajo y acorde. */
Buf beat (float amp, int n, double sr = SR)
{
    Buf b (2, n); Random r (7);
    const double q = 60.0 / 124.0;  double pk = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, k = std::fmod (t, q), s = std::fmod (t + q, 2 * q), h = std::fmod (t + q * 0.5, q);
        double v = 0.95 * std::sin (6.2832 * (46 * k + 7.2 * (1 - std::exp (-k * 34)))) * std::exp (-k * 8);
        v += 0.18 * std::sin (6.2832 * 87.3 * t);
        for (double f : { 349.0, 440.0, 523.0, 698.0, 1046.0, 2093.0 }) v += 0.05 * std::sin (6.2832 * f * t) * (0.6 + 0.4 * std::sin (t * 3 + f));
        const double nz = r.nextDouble() * 2 - 1;
        pk = 0.75 * pk + 0.25 * nz;
        v += 0.5 * (0.6 * nz + pk) * std::exp (-s * 26) + 0.10 * nz * std::exp (-h * 60);
        b.setSample (0, i, amp * (float) (v + 0.03 * std::sin (6.2832 * 660 * t)));  b.setSample (1, i, amp * (float) (v * 0.93 + 0.03 * nz));
    }
    return b;
}
/** Ruido con el espectro de una mezcla urbana: sirve para medir balance y volumen. */
Buf music (int n, int target = 0, double sr = SR, float amp = 0.12f)
{
    int order = 1; while ((1 << order) < n) ++order;
    const int N = 1 << order;  dsp::FFT fft (order);  Random r (3);  Buf b (2, n);
    for (int c = 0; c < 2; ++c)
    {
        std::vector<dsp::Complex<float>> f ((size_t) N), t ((size_t) N);
        for (int i = 1; i < N / 2; ++i)
        {
            const double hz = (double) i * sr / N;
            if (hz < 18 || hz > 20000) continue;
            const double m = std::pow (10.0, street::targetDb (target, (float) hz) / 20.0) / std::sqrt (hz), p = r.nextDouble() * 6.2831853;
            f[(size_t) i] = { (float) (m * std::cos (p)), (float) (m * std::sin (p)) };  f[(size_t) (N - i)] = std::conj (f[(size_t) i]);
        }
        fft.perform (f.data(), t.data(), true);
        for (int i = 0; i < n; ++i) b.setSample (c, i, t[(size_t) i].real());
    }
    for (int i = 0; i < n; ++i) { const float m = 0.5f * (b.getSample (0, i) + b.getSample (1, i)), s = 0.28f * (b.getSample (0, i) - b.getSample (1, i)); b.setSample (0, i, m + s); b.setSample (1, i, m - s); }
    b.applyGain (amp / b.getRMSLevel (0, 0, n));
    return b;
}
struct Rig
{
    Engine e;  int block;  double sr;  street::ImpulseBank bank;
    explicit Rig (const Settings& s, int blk = 256, double rate = SR, int ch = 2) : block (blk), sr (rate) { load (s.device); e.prepare (sr, block, ch, s); }
    void load (int d) { e.setImpulse (d, bank.get (d, sr), false); }
    void run (Buf& b, const Settings& s, int from = 0, int count = -1)
    {
        if (count < 0) count = b.getNumSamples() - from;
        for (int p = from; p < from + count; p += block)
        {
            float* ch[2] { b.getWritePointer (0) + p, b.getWritePointer (b.getNumChannels() - 1) + p };
            Buf v (ch, b.getNumChannels(), jmin (block, from + count - p));
            watching = true;  e.process (v, s);  watching = false;
        }
    }
};
double maxDiff (const Buf& a, const Buf& b, int from = 0)
{
    double d = 0;
    for (int c = 0; c < a.getNumChannels(); ++c) for (int i = from; i < a.getNumSamples(); ++i) d = jmax (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return d;
}
/** Energia por encima de 8 kHz en ventanas de 2 ms: un clic la dispara, un fundido limpio no. */
double worstBurst (const Buf& b, int from, int to)
{
    double worst = 0;
    for (int p = from; p + 96 < to; p += 48)
    {
        double s = 0;
        for (int i = p; i < p + 96; ++i) { const double d = b.getSample (0, i) - 4.0 * b.getSample (0, i - 1) + 6.0 * b.getSample (0, i - 2) - 4.0 * b.getSample (0, i - 3) + b.getSample (0, i - 4); s += d * d; }
        worst = jmax (worst, std::sqrt (s / 96) / 16.0);
    }
    return worst;
}
double loud (const Buf& b, int from) { double s = 0; Buf c (b); for (int ch = 0; ch < c.getNumChannels(); ++ch) {
    // K aproximado: paso alto de 38 Hz + realce de +4 dB por encima de 1.7 kHz
    auto hs = dsp::IIR::Coefficients<float>::makeHighShelf (SR, 1682.0f, 0.707f, Decibels::decibelsToGain (4.0f)); auto hp = dsp::IIR::Coefficients<float>::makeHighPass (SR, 38.0f, 0.5f);
    dsp::IIR::Filter<float> f1 (hs), f2 (hp); for (int i = 0; i < c.getNumSamples(); ++i) { const double v = f2.processSample (f1.processSample (c.getSample (ch, i))); if (i >= from) s += v * v; } }
    return -0.691 + 10.0 * std::log10 (s / (b.getNumSamples() - from) + 1e-12); }

Settings modeA (int device) { Settings s; s.device = device; return s; }
Settings modeB() { Settings s; s.modeB = true; return s; }

//==============================================================================
void testTone()
{
    std::cout << "Balance y EQ" << std::endl;
    street::Curve flat;  for (int i = 0; i < street::kPoints; ++i) flat[(size_t) i] = street::targetDb (0, street::pointHz (i)) - 20.0f;
    check (street::matchPercent (street::deviation (flat, 0)) > 99.0f, "Una mezcla igual al objetivo da 100 %");
    auto bad = flat;
    for (int i = 0; i < street::kPoints; ++i) { const float f = street::pointHz (i); bad[(size_t) i] += f < 70 ? 7.0f : f > 2500 && f < 5000 ? 6.0f : 0.0f; }
    const auto dv = street::deviation (bad, 0);
    const auto j = street::judge (dv, street::tv, {});
    check (j.verdict == street::Verdict::bad && (j.first.issue == street::Issue::subHot || j.first.issue == street::Issue::harsh), "Exceso de sub y medios-agudos: BAD MIX", street::describe (j, street::tv).problem);
    check (street::judge (street::deviation (flat, 0), street::phone, {}).verdict == street::Verdict::good, "Mezcla equilibrada: GOOD MIX");

    street::Bands b {{ { 45, 0, 0.7f }, { 220, 0, 1 }, { 1000, 0, 1 }, { 3500, 0, 1.2f }, { 8500, 0, 0.7f } }};
    const auto g = street::matchGains (bad, 0, b, SR);
    for (size_t i = 0; i < 5; ++i) b[i].db = g[i];
    auto fixedMix = bad;  for (int i = 0; i < street::kPoints; ++i) fixedMix[(size_t) i] += street::eqDb (b, street::pointHz (i), SR);
    const float before = street::matchPercent (dv), after = street::matchPercent (street::deviation (fixedMix, 0));
    check (after > before + 8.0f, "MATCH TO TARGET acerca la mezcla", String (roundToInt (before)) + " % -> " + String (roundToInt (after)) + " %");
    bool limited = true;  for (float v : g) limited = limited && std::abs (v) <= 6.0f;
    check (limited, "MATCH nunca pasa de 6 dB");

    // la curva dibujada es la que suena
    Settings s = modeB();  s.autoGain = false;  s.eq = {{ { 60, 5, 0.7f }, { 250, -4, 1.4f }, { 1000, 3, 1 }, { 3500, -6, 2 }, { 9000, 4, 0.7f } }};
    double err = 0;
    for (double hz : { 40.0, 100.0, 250.0, 700.0, 1000.0, 3500.0, 9000.0, 14000.0 })
    {
        Rig r (s);  auto x = sine (hz, 0.1f, 48000);  const auto in = x;  r.run (x, s);
        err = jmax (err, std::abs (dB (x.getRMSLevel (0, 24000, 24000) / in.getRMSLevel (0, 24000, 24000)) - street::eqDb (s.eq, (float) hz, SR)));
    }
    check (err < 0.05, "La curva del EQ coincide con el audio", "error " + String (err, 3) + " dB");
}

void testDevices()
{
    std::cout << "Equipos" << std::endl;
    const auto src = music (48000 * 6);
    double ref = loud (src, 48000);
    for (int d = 0; d < street::kDevices; ++d)
    {
        auto s = modeA (d);
        const auto ir = street::synthesise (d, SR);
        auto x = src;  Rig r (s);  r.run (x, s);
        const double same = loud (x, 48000) - ref;
        s.autoGain = false;  auto y = src;  Rig r2 (s);  r2.run (y, s);
        auto at = [&] (float hz) { return ir->response[(size_t) roundToInt (street::hzToX (hz) * 95.0f)]; };
        check (std::abs (same) < 1.6 && x.getMagnitude (0, x.getNumSamples()) < 4.0f, String (street::deviceName (d)).paddedRight (' ', 14),
               "AUTO-GAIN " + String (same, 1) + " dB, real " + String (loud (y, 48000) - ref, 1) + " dB, 50/100/1k/10k: " + String (at (50), 0) + "/" + String (at (100), 0) + "/" + String (at (1000), 0) + "/" + String (at (10000), 0)
               + ", IR " + String (roundToInt (ir->fromLeft.getNumSamples() / 48.0)) + " ms");
        if (d == street::phone || d == street::laptop) check (at (1000) - at (100) > 24.0f, "  no reproduce graves");
        if (d == street::car || d == street::club) check (at (50) - at (1000) > 6.0f, "  refuerza graves");
    }
    {   // las IR suenan igual a cualquier frecuencia de muestreo
        double worst = 0;
        for (int d = 1; d < street::kDevices; ++d)
        {
            const auto a = street::synthesise (d, 44100), b = street::synthesise (d, 96000);
            for (float hz : { 60.0f, 200.0f, 1000.0f, 4000.0f, 10000.0f }) { const float x = street::bandMean (a->response, hz / 1.4f, hz * 1.4f), y = street::bandMean (b->response, hz / 1.4f, hz * 1.4f); if (x > -30) worst = jmax (worst, (double) std::abs (x - y)); }
        }
        check (worst < 2.0, "Mismo caracter a 44.1 y 96 kHz", "diferencia max. " + String (worst, 1) + " dB");
    }
    {   // el China Spk es mono de verdad
        auto s = modeA (street::china);  Rig r (s);  auto x = sine (400, 0.1f, 48000);  x.applyGain (1, 0, 48000, -1.0f);  r.run (x, s);
        check (dB (x.getRMSLevel (0, 24000, 24000)) < -60, "China Spk suma a mono: el Side puro desaparece");
    }
    {   // distorsion del cono al subir el volumen
        auto thd = [] (float drive) { auto s = modeA (street::china); s.driveDb = drive; Rig r (s); auto x = sine (90, 0.4f, 96000); r.run (x, s);
            auto tone = [&] (double hz) { double re = 0, im = 0; for (int i = 48000; i < 96000; ++i) { re += x.getSample (0, i) * std::cos (6.283185307 * hz * i / SR); im += x.getSample (0, i) * std::sin (6.283185307 * hz * i / SR); } return std::hypot (re, im); };
            return 100.0 * std::hypot (tone (270), tone (450)) / tone (90); };
        const double low = thd (-12), high = thd (12);
        check (high > low * 2 && high > 8, "Drive hace distorsionar el altavoz pequeno", "THD " + String (low, 1) + " % -> " + String (high, 1) + " %");
    }
}

void testNoise()
{
    std::cout << "Ruido ambiente" << std::endl;
    const char* names[] { "Traffic", "Room", "Chat" };
    for (int t = 0; t < 3; ++t)
    {
        String line;  bool ok = true;
        for (int d = 0; d < street::kDevices; ++d)
        {
            auto s = modeA (d);  s.noise = 100;  s.noiseType = t;
            Rig r (s);  Buf x (2, 48000 * 10);  x.clear();  r.run (x, s);
            const double l = loud (x, 48000);  line << String (l, 1) << "/" << String (roundToInt (dB (x.getMagnitude (0, x.getNumSamples())))) << " ";  ok = ok && l > -23 && l < -10 && x.getMagnitude (0, x.getNumSamples()) < 1.5f;
        }
        check (ok, String (names[t]) + " al 100 %, LUFS por equipo", line);
        // energia por debajo de 500 Hz
        auto s = modeA (street::car);  s.noise = 100;  s.noiseType = t;  Rig r (s);  Buf x (2, 1 << 18);  x.clear();  r.run (x, s);
        dsp::FFT f (18);  std::vector<float> w (1 << 19);  std::copy_n (x.getReadPointer (0), 1 << 18, w.data());  f.performFrequencyOnlyForwardTransform (w.data());
        double lo = 0, all = 0;  for (int i = 60; i < (1 << 17); ++i) { const double p = (double) w[(size_t) i] * w[(size_t) i]; all += p; if (i * SR / (1 << 18) < 500) lo += p; }
        check (lo / all > (t == 2 ? 0.25 : 0.6), "  se concentra en graves y medios-graves", String (roundToInt (100 * lo / all)) + " % bajo 500 Hz");
    }
    auto s = modeA (street::car);  s.noise = 80;  s.noiseMute = true;  Rig r (s);  Buf x (2, 48000);  x.clear();  r.run (x, s);
    check (x.getMagnitude (0, 48000) == 0.0f, "MUTE deja silencio total");
}

void testSafety()
{
    std::cout << "Exportacion y bypass" << std::endl;
    const auto in = beat (0.6f, 48000 * 2);
    auto exact = [&] (const Settings& s, const char* what) { Rig r (s); auto x = in; r.run (x, s); check (maxDiff (x, in) == 0.0, what); };
    auto s = modeA (street::phone);  s.noise = 70;
    { auto q = s; q.offline = true;       exact (q, "Export Guard: el render offline sale identico a la entrada, bit a bit"); }
    { auto q = s; q.simulation = false;   exact (q, "BYPASS SIM: identico a la entrada"); }
    { auto q = s; q.bypass = true;        exact (q, "BYPASS: identico a la entrada"); }
    exact (modeB(), "Modo B con EQ plana: identico a la entrada");
    { auto q = s; q.offline = true; q.exportGuard = false; Rig r (q); auto x = in; r.run (x, q); check (maxDiff (x, in) > 0.1, "Con Export Guard apagado la simulacion si se imprime"); }
}

void testClicks()
{
    std::cout << "Cambios sin clics" << std::endl;
    constexpr int N = 48000 * 3, at = 48000 * 3 / 2 / 256 * 256;
    auto trial = [&] (const char* what, Settings a, Settings b, int newDevice = -1)
    {
        Rig r (a);  auto x = sine (110, 0.35f, N);
        r.run (x, a, 0, at);
        if (newDevice >= 0) { r.load (newDevice); Thread::sleep (60); }
        r.run (x, b, at, N - at);
        const double base = jmax (worstBurst (x, 24000, at - 512), worstBurst (x, at + 30000, N)), burst = worstBurst (x, at - 256, at + 24000);
        // salto de nivel: ninguna ventana de 10 ms puede superar al mas fuerte de los dos estados
        double pk = 0, limit = jmax (x.getMagnitude (0, 24000, at - 25000), x.getMagnitude (0, at + 30000, N - at - 30000));
        pk = x.getMagnitude (0, at, 24000);
        check (dB (burst) < jmax (dB (base) + 6.0, -78.0) && pk < limit * 1.35, what, "rafaga " + String (roundToInt (dB (burst))) + " dBFS (reposo " + String (roundToInt (dB (base))) + "), pico " + String (dB (pk / limit), 1) + " dB");
    };
    for (int d : { (int) street::car, (int) street::phone, (int) street::club }) { trial (("A -> B desde " + String (street::deviceName (d))).toRawUTF8(), modeA (d), modeB());  trial (("B -> A hacia " + String (street::deviceName (d))).toRawUTF8(), modeB(), modeA (d)); }
    { auto a = modeA (street::car), b = a; b.simulation = false; trial ("BYPASS SIM", a, b); trial ("BYPASS SIM, regreso", b, a); }
    { auto a = modeA (street::car), b = a; b.bypass = true; trial ("BYPASS general", a, b); trial ("BYPASS general, regreso", b, a); }
    trial ("Cambio de equipo CAR -> CLUB", modeA (street::car), modeA (street::club), street::club);
    trial ("Cambio de equipo CAR -> STUDIO", modeA (street::car), modeA (street::studio), street::studio);
    trial ("Cambio de equipo STUDIO -> TV", modeA (street::studio), modeA (street::tv), street::tv);
    { auto a = modeB(), b = a; b.eq[2] = { 110, 9, 1 }; trial ("Banda del EQ de 0 a +9 dB", a, b); trial ("Banda del EQ de +9 a 0 dB", b, a); auto c = b; c.eqOn = false; trial ("EQ BYPASS", b, c); }
    { auto a = modeB(), b = a; b.mono = true; b.driveDb = 6; b.autoGain = false; trial ("MONO + Drive", a, b); }
}

void testAnalyzer()
{
    std::cout << "Medidores (hilo aparte)" << std::endl;
    auto measure = [] (Buf x, const std::function<void (street::Analyzer&)>& look, double sr = SR)
    {
        street::Analyzer a;  a.prepare (sr);  a.open();  Thread::sleep (30);
        for (int p = 0; p + 512 <= x.getNumSamples(); p += 512)
        {
            const float *l = x.getReadPointer (0) + p, *r = x.getReadPointer (1) + p;
            a.push (l, r, l, r, 512);
            if (p % 16384 == 0) Thread::sleep (4);
        }
        Thread::sleep (250);  look (a);  a.close();
    };
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        measure (sine (997, std::pow (10.0f, -23.0f / 20.0f), (int) sr * 6, sr), [sr] (auto& a) { check (std::abs (a.shortTerm + 23.0f) < 0.1f && std::abs (a.integrated + 23.0f) < 0.1f, "LUFS: tono de 997 Hz a -23 dBFS, " + String (sr / 1000, 1) + " kHz", String (a.shortTerm.load(), 2) + " / " + String (a.integrated.load(), 2)); }, sr);
    {   // compuerta relativa: 10 s a -20 y 10 s a -45 no deben bajar el integrado (EBU 3341)
        auto x = sine (997, 0.1f, 48000 * 20);  x.applyGain (48000 * 10, 48000 * 10, 0.056f);
        measure (x, [] (auto& a) { check (std::abs (a.integrated + 20.0f) < 0.3f, "LUFS integrado con compuerta", String (a.integrated.load(), 2)); });
    }
    measure (sine (300, 0.2f, 48000 * 3), [] (auto& a) { check (a.correlation > 0.99f && a.side < 0.5f, "Fase +1 y Side 0 % en mono"); });
    { auto x = sine (300, 0.2f, 48000 * 3); x.applyGain (1, 0, x.getNumSamples(), -1.0f); measure (x, [] (auto& a) { check (a.correlation < -0.99f && a.side > 99.0f, "Fase -1 y Side 100 % en contrafase"); }); }
    for (int t = 0; t < 3; ++t)
        measure (music (48000 * 12, t), [t] (auto& a) { street::Curve c; for (size_t i = 0; i < c.size(); ++i) c[i] = a.spectrum[i]; const float m = street::matchPercent (street::deviation (c, t));
            check (a.ready() && m > 95.0f, String ("Balance medido contra el objetivo ") + street::targetNames[t], String (roundToInt (m)) + " %"); });
}

void testRobust()
{
    std::cout << "Estabilidad y rendimiento" << std::endl;
    allocations = 0;
    Random rnd (11);  bool finite = true;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (int ch : { 1, 2 })
        {
            auto s = modeA (street::car);  Rig r (s, 512, sr, ch);
            for (int k = 0; k < 160; ++k)
            {
                if (k % 7 == 0) { s.device = rnd.nextInt (7); r.load (s.device); }
                if (k % 5 == 0) s.modeB = rnd.nextBool();
                if (k % 11 == 0) { s.noise = rnd.nextFloat() * 100; s.noiseType = rnd.nextInt (3); s.bypass = rnd.nextInt (4) == 0; s.wet = rnd.nextInt (3) == 0 ? 40.0f : 100.0f; }
                for (auto& b : s.eq) b = { 20.0f + rnd.nextFloat() * 19000.0f, rnd.nextFloat() * 24 - 12, 0.3f + rnd.nextFloat() * 5 };
                s.driveDb = rnd.nextFloat() * 36 - 18;
                const int n = 1 + rnd.nextInt (900);                       // a veces mas grande de lo prometido
                Buf b (ch, n);  for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, rnd.nextFloat() * 2 - 1);
                watching = true;  r.e.process (b, s);  watching = false;
                for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) finite = finite && std::isfinite (b.getSample (c, i)) && std::abs (b.getSample (c, i)) < 200.0f;
            }
        }
    check (finite, "Cambios al azar, 44.1 a 192 kHz, mono y estereo, bloques de 1 a 900");
    check (allocations.load() == 0, "El hilo de audio no reserva memoria", String (allocations.load()) + " reservas");

    auto cpu = [] (const char* what, Settings s, int block, double limit)
    {
        Rig r (s, block);  auto x = music (48000 * 8);  Buf warm (x);  r.run (warm, s, 0, 48000);
        const auto t = Time::getHighResolutionTicks();  r.run (x, s);
        const double pc = 100.0 * Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t) / 8.0;
        check (pc < limit, String ("CPU ") + what + ", bloque " + String (block), String (pc, 2) + " % de un nucleo");
    };
    for (int block : { 64, 512 })
    {
        auto a = modeA (street::club);  a.noise = 60;  a.noiseType = 2;
        cpu ("peor caso: CLUB + Chat", a, block, 25);
        cpu ("CAR sin ruido", modeA (street::car), block, 18);
        auto b = modeB();  for (auto& q : b.eq) q = { 500, 4, 1 };
        cpu ("modo B con 5 bandas", b, block, 4);
        auto off = a;  off.simulation = false;  cpu ("simulacion en bypass", off, block, 2);
    }
}

void testPlugin()
{
    std::cout << "Plugin" << std::endl;
    StreetCheckProcessor p;  p.setPlayConfigDetails (2, 2, SR, 512);  p.prepareToPlay (SR, 512);
    check (p.getLatencySamples() == 0, "Latencia cero");
    MidiBuffer m;
    p.setNonRealtime (true);
    { const auto in = beat (0.5f, 512 * 40); auto x = in; for (int i = 0; i < 40; ++i) { float* ch[2] { x.getWritePointer (0) + i * 512, x.getWritePointer (1) + i * 512 }; Buf v (ch, 2, 512); p.processBlock (v, m); }
      check (maxDiff (x, in, 4096) == 0.0, "Render offline desde el plugin: limpio aunque el modo A este activo"); }
    p.setNonRealtime (false);

    p.applyFactoryPreset (6);  p.setFromGui (id::eqDb[2], 3.5f);  p.setFromGui (id::mode, 1);
    MemoryBlock state;  p.getStateInformation (state);
    StreetCheckProcessor q;  q.setPlayConfigDetails (2, 2, SR, 512);  q.setStateInformation (state.getData(), (int) state.getSize());  q.prepareToPlay (SR, 512);
    check (q.presetName == p.presetName && q.value (id::device) == (float) street::phone && std::abs (q.value (id::eqDb[2]) - 3.5f) < 0.06f && q.value (id::mode) > 0.5f, "La sesion se guarda y se recupera");
    p.applyFactoryPreset (0);
    check (std::abs (p.value (id::eqDb[2]) - 3.5f) < 0.06f, "Un preset de escucha no borra tu EQ");
    p.undo();  check (p.value (id::device) == (float) street::phone, "Undo");

    // IR del usuario
    const auto wav = File::createTempFile ("wav");
    { WavAudioFormat f; std::unique_ptr<OutputStream> o = std::make_unique<FileOutputStream> (wav); auto w = f.createWriterFor (o, AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (24)); Buf ir (1, 4000); ir.clear(); ir.setSample (0, 900, 0.8f); ir.setSample (0, 1400, 0.3f); w->writeFromAudioSampleBuffer (ir, 0, 4000); }
    check (p.loadUserImpulse (street::tv, wav) && p.userImpulseName (street::tv).isNotEmpty(), "Carga una IR propia en .wav");
    const auto junk = File::createTempFile ("wav");  junk.replaceWithText ("no soy audio");
    check (! p.loadUserImpulse (street::tv, junk), "Rechaza un archivo que no es audio");
    wav.deleteFile();  junk.deleteFile();

    // con la ventana cerrada no hay analisis
    check (! p.engine.analyzer.wantsAudio(), "Ventana cerrada: analisis en pausa");
    { std::unique_ptr<AudioProcessorEditor> e (p.createEditor()); check (p.engine.analyzer.wantsAudio(), "Ventana abierta: analisis activo"); }
    check (! p.engine.analyzer.wantsAudio(), "Al cerrar vuelve a pausarse");
}

/** Un DAW real: el audio corre en su hilo mientras la ventana se abre, se dibuja y cambia todo. */
void testThreads()
{
    std::cout << "Audio y ventana a la vez" << std::endl;
    StreetCheckProcessor p;  p.setPlayConfigDetails (2, 2, SR, 256);  p.prepareToPlay (SR, 256);
    std::atomic<bool> quit { false };  std::atomic<int> blocks { 0 };  std::atomic<bool> finite { true };
    std::thread audio ([&]
    {
        const auto src = beat (0.5f, 256 * 200);  MidiBuffer m;
        while (! quit)
        {
            Buf v (2, 256);  const int k = blocks % 200;  for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, src, c, k * 256, 256);
            p.processBlock (v, m);  if (! std::isfinite (v.getMagnitude (0, 256))) finite = false;
            ++blocks;  Thread::sleep (1);
        }
    });
    Random r (5);
    for (int k = 0; k < 6; ++k)
    {
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());  auto* e = dynamic_cast<StreetCheckEditor*> (ed.get());
        for (int i = 0; i < 12; ++i)
        {
            p.applyFactoryPreset (r.nextInt (13));  p.setFromGui (id::mode, (float) (i % 2));  p.setFromGui (id::eqDb[i % 5], r.nextFloat() * 12 - 6);
            p.setFromGui (id::sim, r.nextInt (4) > 0 ? 1.0f : 0.0f);  e->advance (0.03f);  Thread::sleep (12);
        }
        p.matchToTarget();
        MemoryBlock b;  p.getStateInformation (b);  p.setStateInformation (b.getData(), (int) b.getSize());
    }
    quit = true;  audio.join();
    check (finite && blocks > 200, "Sin fallos", String (blocks.load()) + " bloques");
}

//==============================================================================
void shots (const File& dir)
{
    dir.createDirectory();
    StreetCheckProcessor p; p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512); p.uiScale = 1.0f;
    auto shot = [&] (const String& name, const Buf& src, float scale = 1.0f, int click = -1)
    {
        p.uiScale = scale;
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); auto* e = dynamic_cast<StreetCheckEditor*> (ed.get());
        p.prepareToPlay (48000, 512);
        for (int i = 0; i < 620; ++i) { Buf v (2, 512); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, src, c, i * 512, 512); MidiBuffer m; p.processBlock (v, m); if (i % 8 == 0) Thread::sleep (2); if (i > 300) e->advance (512.0f / 48000.0f); if (i == 440 && click >= 0) p.matchToTarget(); }
        const auto t0 = Time::getHighResolutionTicks();
        auto im = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        std::cout << "  " << name << "  pintado completo " << String (1000 * Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0), 1) << " ms" << std::endl;
        auto file = dir.getChildFile (name); file.deleteFile(); FileOutputStream o (file); PNGImageFormat().writeImageToStream (im, o);
    };
    auto good = music (512 * 620, 0, 48000, 0.13f), hot = good;
    { auto k = beat (0.45f, 512 * 620); for (int c = 0; c < 2; ++c) { good.addFrom (c, 0, k, c, 0, 512 * 620, 0.25f); hot.addFrom (c, 0, k, c, 0, 512 * 620, 1.0f); }
      auto h = sine (3300, 0.02f, 512 * 620); for (int c = 0; c < 2; ++c) hot.addFrom (c, 0, h, c, 0, 512 * 620); }
    shot ("A-car.png", hot);
    { auto worse = hot; auto h = sine (3300, 0.05f, 512 * 620), l = sine (42, 0.30f, 512 * 620); for (int c = 0; c < 2; ++c) { worse.addFrom (c, 0, h, c, 0, 512 * 620); worse.addFrom (c, 0, l, c, 0, 512 * 620); } p.applyFactoryPreset (3); shot ("A-bad.png", worse); }
    p.applyFactoryPreset (6); shot ("A-phone.png", hot);
    for (int d : { 0, 3, 4, 5, 6 }) { p.applyFactoryPreset (0); p.setFromGui (id::device, (float) d); shot ("A-dev" + String (d) + ".png", good); }
    p.applyFactoryPreset (0); p.setFromGui (id::sim, 0); shot ("A-bypass.png", good);
    p.setFromGui (id::sim, 1); p.setFromGui (id::mode, 1); shot ("B.png", hot);
    shot ("B-match.png", hot, 1.0f, 1);
    p.setFromGui (id::mode, 0); shot ("A-small.png", good, 0.6f);
}
} // namespace

/** Exporta las IR de fábrica para la vista previa web: así el navegador usa exactamente las mismas. */
void exportImpulses (const File& f)
{
    f.deleteFile();  FileOutputStream o (f);
    for (int d = 1; d < street::kDevices; ++d)
    {
        const auto ir = street::synthesise (d, 48000);
        const int n = ir->fromLeft.getNumSamples();
        const float peak = jmax (ir->fromLeft.getMagnitude (0, n), ir->fromRight.getMagnitude (0, n));
        o.writeInt (n);  o.writeFloat (peak);
        for (float v : ir->response) o.writeFloat (v);
        for (auto* b : { &ir->fromLeft, &ir->fromRight }) for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) o.writeShort ((short) roundToInt (b->getSample (c, i) / peak * 32767.0f));
    }
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc == 3 && String (argv[1]) == "--irs") { exportImpulses (File::getCurrentWorkingDirectory().getChildFile (String (argv[2]))); return 0; }
    if (argc == 2 && String (argv[1]) == "--threads") { testThreads(); return failures; }
    if (argc < 3) { testTone(); testDevices(); testNoise(); testSafety(); testClicks(); testAnalyzer(); testRobust(); testPlugin(); testThreads(); }
    if (argc > 1) shots (File::getCurrentWorkingDirectory().getChildFile (String (argv[1])));
    std::cout << (failures == 0 ? "\nTODO CORRECTO" : "\nFALLOS: " + String (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
