#include "Devices.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace street
{
namespace
{
constexpr double pi = juce::MathConstants<double>::pi;
using Table = std::array<Pt, 24>;
struct Mode { float hz, q, db; };
struct Tap  { float ms, db; };

struct Acoustics
{
    Table curve;                          // respuesta en el eje del altavoz izquierdo
    std::array<Mode, 4> modes;            // resonancias de caja, cabina o carcasa
    float rightDb, rightMs, rightHp;      // diferencia del altavoz derecho (posición, auricular del teléfono...)
    float crossDb, crossMs, crossLp;      // lo que llega al oído contrario
    std::array<Tap, 7> early;             // primeras reflexiones
    float earlyLp;
    float tailDb, rtLow, rtMid, rtHigh;   // caída difusa del lugar
    float ripple;                         // textura fina de la respuesta
    float length;                         // segundos
    bool  mono;
};

const Acoustics& acoustics (int d)
{
    static const std::array<Acoustics, 6> all {{
      { // SUV: ganancia de cabina en graves, valle en 200-300 Hz, brillo de parabrisas y conductor descentrado
        {{ {20,6},{30,9},{40,10.5f},{50,11},{63,9},{80,6},{100,4},{125,1.5f},{160,-1},{200,-3},{250,-3.5f},{315,-2},{400,-1},{630,0},{1000,-1},{1600,1.5f},{2500,3},{3200,1.5f},{4000,-1},{6300,0},{8000,-2},{10000,-4},{12500,-7},{20000,-20} }},
        {{ {47,5,2.5f},{92,6,-3},{138,7,2.5f},{520,5,-2} }},
        -1.6f, 1.9f, 0,   -3.5f, 0.45f, 3500,
        {{ {1.1f,-7},{1.9f,-8},{2.7f,-9},{3.9f,-10.5f},{5.2f,-12},{6.8f,-14},{8.9f,-16} }}, 6500,
        -15, 0.12f, 0.07f, 0.045f, 1.3f, 0.16f, false },
      { // Smartphone: casi nada por debajo de 500 Hz, pico de presencia, auricular superior como segundo canal
        {{ {20,-80},{60,-70},{100,-58},{150,-48},{200,-39},{250,-32},{315,-24},{400,-15.5f},{500,-8},{630,-3},{800,1},{1000,3},{1300,2},{2000,1},{2700,4},{3500,7},{4500,4.5f},{6000,0},{8000,3},{10000,0},{12500,-5},{14500,-9},{16000,-13},{20000,-26} }},
        {{ {930,4,2.5f},{1750,8,-3},{3400,5,2},{7600,8,2.5f} }},
        -2.5f, 0.12f, 820,  -2.2f, 0.09f, 9000,
        {{ {0.21f,-9},{0.38f,-12},{0.62f,-14},{1.3f,-20},{2.4f,-24},{4.1f,-27},{7.0f,-30} }}, 9000,
        -30, 0.10f, 0.12f, 0.08f, 1.8f, 0.09f, false },
      { // TV: altavoces hacia abajo contra el mueble y salón amueblado
        {{ {20,-60},{40,-42},{50,-36},{63,-30},{80,-23},{100,-17},{125,-11},{160,-6},{200,-3},{250,0},{315,2},{400,1.5f},{630,-1},{1000,0},{1600,-1},{2500,1},{4000,-2.5f},{5000,-1.5f},{6300,-2.5f},{8000,-4},{10000,-6},{12500,-8.5f},{16000,-13},{20000,-22} }},
        {{ {182,6,3.5f},{420,8,3},{1150,6,-2.5f},{2900,6,1.5f} }},
        0, 0.05f, 0,  -3, 0.22f, 5000,
        {{ {0.55f,-6},{3.1f,-13},{5.7f,-14},{8.3f,-15},{11.9f,-17},{16.4f,-18},{22.0f,-20} }}, 5000,
        -17, 0.42f, 0.34f, 0.22f, 1.5f, 0.36f, false },
      { // Bocina Bluetooth económica: una sola fuente, reflex inflado en 100-125 Hz y plástico que vibra
        {{ {20,-70},{40,-32},{50,-21},{63,-9},{80,2},{100,8},{125,9},{160,5.5f},{200,1.5f},{250,-1},{400,-3},{630,-4},{1000,-2},{1600,0},{2500,3},{3200,4.5f},{4000,5},{6300,2},{8000,0},{10000,-3},{12500,-8},{14000,-11},{16000,-16},{20000,-28} }},
        {{ {106,5,3.5f},{312,9,4},{745,8,3.5f},{5200,6,2} }},
        0, 0, 0,  0, 0, 20000,
        {{ {0.8f,-10},{2.3f,-14},{4.6f,-16},{7.7f,-18},{12.1f,-20},{18.0f,-22},{25.0f,-24} }}, 6000,
        -21, 0.30f, 0.26f, 0.18f, 2.2f, 0.27f, true },
      { // Portátil: rejillas junto al teclado, reflejo en la mesa y en la pantalla
        {{ {20,-75},{60,-62},{100,-50},{150,-36},{200,-25},{250,-17},{315,-10},{400,-5},{500,-2},{630,1},{800,2},{1000,0},{1600,-2},{2500,2},{3200,4},{4000,3},{5000,-2},{6300,0},{8000,2},{10000,-1},{12500,-4},{14000,-6.5f},{16000,-10},{20000,-20} }},
        {{ {610,5,3},{1420,8,-3.5f},{2850,7,2.5f},{5100,7,-3} }},
        0, 0.03f, 0,  -4, 0.18f, 8000,
        {{ {0.34f,-6.5f},{0.71f,-10},{1.5f,-15},{4.8f,-21},{8.8f,-23},{13.5f,-25},{19.0f,-27} }}, 9000,
        -26, 0.30f, 0.28f, 0.20f, 1.9f, 0.20f, false },
      { // Club / PA: subgraves acoplados, sala grande y agudos que se pierden con la distancia
        {{ {20,-6},{30,3},{40,8},{50,10},{63,10},{80,9},{100,6.5f},{125,4},{160,1},{250,-1},{400,0},{800,0},{1250,-0.5f},{1600,0},{2500,2},{4000,2},{5000,0.5f},{6300,-1},{8000,-3},{10000,-5},{12500,-8},{14000,-10.5f},{16000,-14},{20000,-22} }},
        {{ {44,4,2.5f},{71,6,-3},{118,5,2.5f},{1800,4,1.5f} }},
        0, 0.7f, 0,  -5, 0.27f, 2500,
        {{ {6.1f,-10},{11.4f,-11},{17.2f,-12},{24.5f,-13},{33.8f,-14},{45.0f,-15},{61.0f,-17} }}, 4500,
        -13, 1.15f, 0.85f, 0.45f, 1.4f, 0.75f, false } }};
    return all[(size_t) juce::jlimit (0, 5, d - 1)];
}

using Cx = std::complex<double>;
/** FFT propia en doble precisión: se usa solo al preparar, fuera del audio. */
void fft (std::vector<Cx>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    std::vector<Cx> tw (n / 2);
    for (size_t i = 0; i < n / 2; ++i) tw[i] = std::polar (1.0, (inverse ? 2.0 : -2.0) * pi * (double) i / (double) n);
    for (size_t len = 2; len <= n; len <<= 1)
        for (size_t i = 0, step = n / len; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * tw[k * step]; a[i + k] = u + v; a[i + k + len / 2] = u - v; }
    if (inverse) for (auto& v : a) v /= (double) n;
}

/** Espectro de fase mínima a partir de una magnitud en dB. */
template <typename Fn> std::vector<Cx> minimumPhase (size_t n, double sr, Fn db)
{
    std::vector<Cx> c (n);
    for (size_t i = 0; i <= n / 2; ++i)
    {
        const double v = juce::jmax (-90.0, (double) db ((float) juce::jmax (1.0, (double) i * sr / (double) n))) * std::log (10.0) / 20.0;
        c[i] = v;  if (i > 0 && i < n / 2) c[n - i] = v;
    }
    fft (c, true);
    for (size_t i = 1; i < n / 2; ++i) { c[i] *= 2.0; c[n - i] = 0.0; }
    fft (c, false);
    for (auto& v : c) v = std::exp (v);
    return c;
}

double kWeight2 (double f)                          // ponderación K aproximada, en potencia
{
    const double r = f / 1500.0, hp = f * f / (f * f + 38.0 * 38.0), sh = 1.0 + 1.51 * (r * r * r * r) / (1.0 + r * r * r * r);
    return hp * hp * sh;
}

struct Rng { juce::uint32 s; double operator()() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) s / 2147483648.0 - 1.0; } };

/** Volumen percibido del equipo con música típica (0 dB = igual que la mezcla original). */
double loudness (const ImpulseSet& s, Curve* response)
{
    size_t n = 1; while (n < (size_t) s.fromLeft.getNumSamples()) n <<= 1;  n <<= 1;
    std::array<std::vector<Cx>, 4> H;
    for (size_t p = 0; p < 4; ++p)
    {
        H[p].assign (n, {});
        const auto& b = p < 2 ? s.fromLeft : s.fromRight;
        for (int i = 0; i < b.getNumSamples(); ++i) H[p][(size_t) i] = b.getSample ((int) (p & 1), i);
        fft (H[p], false);
    }
    constexpr double rho = 0.6;                     // parecido típico entre L y R en una mezcla
    double num = 0, den = 0;
    std::array<double, kPoints> acc {}; std::array<int, kPoints> cnt {};
    for (size_t i = 1; i < n / 2; ++i)
    {
        const double f = (double) i * s.sampleRate / (double) n;
        if (f < 20.0 || f > 20000.0) continue;
        double p = 0;
        for (size_t e = 0; e < 2; ++e) p += 0.5 * (std::norm (H[e][i]) + std::norm (H[2 + e][i]) + 2.0 * rho * (H[e][i] * std::conj (H[2 + e][i])).real());
        const double w = std::pow (10.0, targetDb (0, (float) f) / 10.0) / f * kWeight2 (f);
        num += w * p;  den += w;
        const float x = hzToX ((float) f) * (float) (kPoints - 1);
        for (int k = juce::jmax (0, (int) std::ceil (x - 1.6f)); k <= juce::jmin (kPoints - 1, (int) (x + 1.6f)); ++k) { acc[(size_t) k] += p; ++cnt[(size_t) k]; }
    }
    if (response != nullptr)
    {
        float last = 0;
        for (size_t k = 0; k < kPoints; ++k) (*response)[k] = last = cnt[k] > 0 ? (float) (10.0 * std::log10 (acc[k] / cnt[k] + 1.0e-9)) : last;
    }
    return 10.0 * std::log10 (num / den + 1.0e-12);
}

void normalise (ImpulseSet& s)
{
    const double db = loudness (s, &s.response);
    const float g = (float) std::pow (10.0, -db / 20.0);
    s.fromLeft.applyGain (g);  s.fromRight.applyGain (g);
    for (auto& v : s.response) v -= (float) db;
}
} // namespace

//==============================================================================
const DriverModel& driver (int d) noexcept
{
    static constexpr std::array<DriverModel, kDevices> m {{
        //  lowHz lowMax  lim  ratio  nivel  ruido: corte, graves
        {   40,   8.0f,   0,   1.0f,  0.0f,  6000, 0.25f },   // Studio
        {   75,   0.95f, -1,   2.0f,  0.0f,  1700, 0.95f },   // Car
        {   520,  0.16f, -9,   4.0f, -9.0f,  8500, 0.10f },   // Smartphone
        {   170,  0.40f, -6,   3.0f, -4.0f,  5000, 0.25f },   // TV
        {   110,  0.26f, -8,   4.0f, -4.0f,  7500, 0.20f },   // China spk
        {   360,  0.18f, -8,   4.0f, -8.0f,  7000, 0.12f },   // Laptop
        {   60,   1.10f, -1,   2.0f,  3.0f,  3800, 0.70f } }};// Club
    return m[(size_t) juce::jlimit (0, kDevices - 1, d)];
}
const char* deviceName (int d) noexcept
{
    static constexpr const char* n[] { "STUDIO / FLAT", "CAR AUDIO", "SMARTPHONE", "TELEVISION", "CHINA SPK", "LAPTOP", "CLUB / PA" };
    return n[juce::jlimit (0, kDevices - 1, d)];
}
const char* deviceScreenName (int d) noexcept
{
    static constexpr const char* n[] { "STUDIO / FLAT", "CAR AUDIO (SUV)", "SMARTPHONE", "TELEVISION", "CHINA SPK (BLUETOOTH)", "LAPTOP", "CLUB / PA" };
    return n[juce::jlimit (0, kDevices - 1, d)];
}

//==============================================================================
ImpulsePtr synthesise (int device, double sr)
{
    auto out = std::make_shared<ImpulseSet>();
    out->sampleRate = sr;
    if (device <= studio)
    {
        out->fromLeft.setSize (2, 8);  out->fromRight.setSize (2, 8);  out->fromLeft.clear();  out->fromRight.clear();
        out->fromLeft.setSample (0, 0, 1.0f);  out->fromRight.setSample (1, 0, 1.0f);
        return out;
    }
    const auto& a = acoustics (device);
    const int len = juce::roundToInt (a.length * sr);
    size_t n = 1; while (n < (size_t) len * 2) n <<= 1;

    // Altavoz: curva + resonancias + textura, en fase mínima
    auto speaker = [&] (int channel)
    {
        std::array<double, 40> phase {};  Rng r { (juce::uint32) (977 * device + 131 * channel + 7) };
        for (auto& p : phase) p = r() * pi;
        return minimumPhase (n, sr, [&, phase, channel] (float f)
        {
            double db = tableDb (a.curve, f);
            for (const auto& m : a.modes) { const double u = m.q * (f / m.hz - m.hz / f); db += m.db / (1.0 + u * u); }
            const double oct = std::log2 (juce::jmax (f, 20.0f) / 20.0);
            double t = 0; for (size_t i = 0; i < phase.size(); ++i) t += std::sin (2.0 * pi * oct * (0.6 + 0.11 * (double) i) + phase[i]);
            db += t * a.ripple / 4.4;
            if (channel == 1 && a.rightHp > 0) { const double q = f / a.rightHp; db += 10.0 * std::log10 (q * q * q * q / (1.0 + q * q * q * q) + 1.0e-7); }
            if (f > sr * 0.46) db -= 40.0 * (f / (sr * 0.46) - 1.0) * 6.0;
            return db;
        });
    };

    // Lugar: directo + primeras reflexiones + cola difusa con caída distinta por banda
    auto place = [&] (float gainDb, float delayMs, float lowpass, juce::uint32 seed)
    {
        std::vector<Cx> h (n);
        std::vector<double> t ((size_t) len, 0.0);
        const double g = std::pow (10.0, gainDb / 20.0);
        auto tap = [&] (double ms, double v) { const double p = ms * 0.001 * sr; const auto i = (size_t) p; const double u = p - (double) i; if (i + 1 < t.size()) { t[i] += v * (1 - u); t[i + 1] += v * u; } };
        for (size_t i = 0; i < a.early.size(); ++i)
        {
            Rng r { seed * 31 + (juce::uint32) i * 97 + 5 };
            // En dos pasos: el orden en que se evalúan los argumentos cambia de un compilador a otro, y el equipo debe sonar igual en todos
            const double sign = r() > -0.25 ? 1.0 : -1.0, jitter = 1.0 + 0.13 * r();
            tap (delayMs + a.early[i].ms * jitter, g * std::pow (10.0, a.early[i].db / 20.0) * sign);
        }
        double z = 0;  const double k = 1.0 - std::exp (-2.0 * pi * a.earlyLp / sr);
        for (auto& v : t) { z += k * (v - z); v = z; }
        Rng r { seed * 7919 + 3 };
        double l1 = 0, l2 = 0;
        const double kl = 1.0 - std::exp (-2.0 * pi * 250.0 / sr), kh = 1.0 - std::exp (-2.0 * pi * 3000.0 / sr);
        const double start = a.early[2].ms * 0.001 * sr, tg = g * std::pow (10.0, a.tailDb / 20.0) * std::sqrt (48000.0 / sr);
        for (size_t i = 0; i < t.size(); ++i)
        {
            const double w = r(), s = (double) i / sr;
            l1 += kl * (w - l1);  l2 += kh * (w - l2);
            const double on = juce::jlimit (0.0, 1.0, ((double) i - start) / (start + 1.0)), off = juce::jmin (1.0, 10.0 * (1.0 - (double) i / (double) t.size()));
            t[i] += 0.16 * tg * on * off * (2.6 * l1 * std::exp (-6.91 * s / a.rtLow) + 1.2 * (l2 - l1) * std::exp (-6.91 * s / a.rtMid) + 0.9 * (w - l2) * std::exp (-6.91 * s / a.rtHigh));
        }
        // sonido directo (el cruzado llega filtrado por la cabeza)
        const double p = delayMs * 0.001 * sr;  const auto i0 = (size_t) p;  const double u = p - (double) i0;
        const double kd = lowpass > 0 ? 1.0 - std::exp (-2.0 * pi * juce::jmin ((double) lowpass, sr * 0.4) / sr) : 1.0;
        double e = g * kd;
        for (size_t i = i0; i + 1 < t.size() && std::abs (e) > 1.0e-7; ++i) { t[i] += e * (1 - u); t[i + 1] += e * u; e *= (1.0 - kd); if (kd >= 1.0) break; }
        for (size_t i = 0; i < t.size(); ++i) h[i] = t[i];
        fft (h, false);
        return h;
    };

    const auto sl = speaker (0), srr = speaker (1);
    auto render = [&] (juce::AudioBuffer<float>& b, int ch, const std::vector<Cx>& sp, std::vector<Cx> room, double scale)
    {
        for (size_t i = 0; i < n; ++i) room[i] *= sp[i] * scale;
        fft (room, true);
        auto* w = b.getWritePointer (ch);
        for (int i = 0; i < len; ++i) w[i] = (float) (room[(size_t) i].real() * juce::jmin (1.0, 8.0 * (1.0 - (double) i / len)));
    };
    out->fromLeft.setSize (2, len);  out->fromRight.setSize (2, len);
    if (a.mono)     // una sola fuente: suma L+R y llega casi igual a los dos oídos
    {
        const auto toL = place (0, 0, 0, 11), toR = place (0, 0.06f, 0, 12);
        for (auto* b : { &out->fromLeft, &out->fromRight }) { render (*b, 0, sl, toL, 0.5); render (*b, 1, sl, toR, 0.5); }
    }
    else
    {
        render (out->fromLeft,  0, sl,  place (0, 0, 0, 11), 1.0);
        render (out->fromLeft,  1, sl,  place (a.crossDb, a.crossMs, a.crossLp, 12), 1.0);
        render (out->fromRight, 1, srr, place (a.rightDb, a.rightMs, 0, 13), 1.0);
        render (out->fromRight, 0, srr, place (a.rightDb + a.crossDb, a.rightMs + a.crossMs, a.crossLp, 14), 1.0);
    }
    normalise (*out);
    return out;
}

ImpulsePtr loadImpulse (const juce::File& file)
{
    juce::AudioFormatManager fm;  fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    if (r == nullptr || r->lengthInSamples < 8 || r->sampleRate < 8000.0) return nullptr;
    const int len = (int) juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * 2.0));
    juce::AudioBuffer<float> b ((int) juce::jmin (2u, r->numChannels), len);
    if (! r->read (&b, 0, len, 0, true, true) || b.getMagnitude (0, len) < 1.0e-5f) return nullptr;
    int first = 0;                                  // quita el silencio inicial: no añade retardo
    const float floorLevel = b.getMagnitude (0, len) * 0.003f;
    while (first < len - 8 && b.getMagnitude (first, 1) < floorLevel) ++first;
    auto out = std::make_shared<ImpulseSet>();
    out->sampleRate = r->sampleRate;
    const int n = len - first;
    out->fromLeft.setSize (2, n);  out->fromRight.setSize (2, n);  out->fromLeft.clear();  out->fromRight.clear();
    out->fromLeft.copyFrom (0, 0, b, 0, first, n);
    out->fromRight.copyFrom (1, 0, b, b.getNumChannels() - 1, first, n);
    normalise (*out);
    return out;
}

ImpulsePtr resample (ImpulsePtr in, double sr)
{
    if (in == nullptr || std::abs (in->sampleRate - sr) < 0.5) return in;
    auto out = std::make_shared<ImpulseSet>();
    out->sampleRate = sr;
    const double ratio = in->sampleRate / sr;
    const int n = in->fromLeft.getNumSamples(), len = (int) ((double) n / ratio) + 1, delay = (int) (juce::WindowedSincInterpolator::getBaseLatency() / ratio + 0.5);
    auto convert = [&] (const juce::AudioBuffer<float>& a, juce::AudioBuffer<float>& b)
    {
        b.setSize (2, len);
        for (int c = 0; c < 2; ++c)
        {
            std::vector<float> src ((size_t) (n + 4096 + (int) (ratio * 64)), 0.0f), dst ((size_t) (len + delay), 0.0f);
            std::copy_n (a.getReadPointer (c), n, src.data());
            juce::WindowedSincInterpolator w;
            w.process (ratio, src.data(), dst.data(), (int) dst.size());
            b.copyFrom (c, 0, dst.data() + delay, len);
        }
    };
    convert (in->fromLeft, out->fromLeft);  convert (in->fromRight, out->fromRight);
    normalise (*out);
    return out;
}

ImpulsePtr ImpulseBank::get (int device, double sr)
{
    const juce::ScopedLock sl (lock);
    auto& e = cache[{ device, juce::roundToInt (sr) }];
    if (e == nullptr) e = synthesise (device, sr);
    return e;
}
} // namespace street
