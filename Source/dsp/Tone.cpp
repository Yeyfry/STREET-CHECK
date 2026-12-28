#include "Tone.h"

namespace street
{
//============================================================================== Objetivos
/*  Nivel relativo por tercio de octava. Forma general: el espectro medio de la música popular grabada converge a
    una misma pendiente descendente (Pestana et al., AES 135, 2013); las variantes ajustan graves y agudos por estilo. */
static const std::array<std::array<Pt, 17>, 3> targets {{
    {{ {20,-14},{31.5f,-3},{40,1},{50,3},{63,3.5f},{80,2.5f},{100,1},{160,-2},{250,-4},{500,-7},{1000,-10},{2000,-13},{4000,-16},{8000,-20},{12500,-24},{16000,-29},{20000,-38} }},
    {{ {20,-20},{31.5f,-7},{40,-2},{50,0},{63,0.5f},{80,0},{100,-1},{160,-3},{250,-4.5f},{500,-7},{1000,-9.5f},{2000,-12},{4000,-15},{8000,-19},{12500,-23},{16000,-28},{20000,-37} }},
    {{ {20,-30},{31.5f,-18},{40,-12},{50,-8},{63,-6},{80,-4},{100,-3},{160,-2.5f},{250,-3},{500,-5},{1000,-8},{2000,-12},{4000,-17},{8000,-22.5f},{12500,-27},{16000,-33},{20000,-42} }} }};

float targetDb (int which, float hz) noexcept { return tableDb (targets[(size_t) std::clamp (which, 0, 2)], hz); }

float toleranceDb (float hz) noexcept
{
    static const std::array<Pt, 7> t {{ {20,8},{45,5.5f},{100,4},{1000,3},{4000,3},{10000,4.2f},{20000,8} }};
    return tableDb (t, hz);
}

float bandMean (const Curve& c, float lo, float hi) noexcept
{
    float s = 0; int n = 0;
    for (int i = 0; i < kPoints; ++i) if (const float f = pointHz (i); f >= lo && f <= hi) { s += c[(size_t) i]; ++n; }
    return n > 0 ? s / (float) n : 0.0f;
}

Curve deviation (const Curve& mix, int target) noexcept
{
    Curve d;
    for (int i = 0; i < kPoints; ++i) d[(size_t) i] = mix[(size_t) i] - targetDb (target, pointHz (i));
    const float ref = bandMean (d, 90.0f, 9000.0f);
    for (auto& v : d) v -= ref;
    return d;
}

float matchPercent (const Curve& dev) noexcept
{
    float s = 0, w = 0;
    for (int i = 0; i < kPoints; ++i)
    {
        const float f = pointHz (i);
        if (f < 32.0f || f > 14000.0f) continue;
        const float k = f < 60.0f || f > 9000.0f ? 0.5f : 1.0f, d = std::clamp (dev[(size_t) i], -18.0f, 18.0f);
        s += k * d * d;  w += k;
    }
    return 100.0f * std::exp (-(s / w) / 24.0f);
}

//============================================================================== EQ (SVF de A. Simper)
SvfCoef makeBand (int index, const Band& b, double sr) noexcept
{
    SvfCoef c;
    const float A = std::pow (10.0f, b.db / 40.0f), q = std::max (0.1f, b.q);
    float g = (float) std::tan (3.14159265358979 * std::min ((double) b.hz, sr * 0.47) / sr);
    if (index == 0)               { g /= std::sqrt (A);  c.k = 1.0f / q;       c.m0 = 1;      c.m1 = c.k * (A - 1);       c.m2 = A * A - 1; }
    else if (index == kBands - 1) { g *= std::sqrt (A);  c.k = 1.0f / q;       c.m0 = A * A;  c.m1 = c.k * (1 - A) * A;   c.m2 = 1 - A * A; }
    else                          {                      c.k = 1.0f / (q * A); c.m0 = 1;      c.m1 = c.k * (A * A - 1);   c.m2 = 0; }
    c.g = g;
    c.a1 = 1.0f / (1.0f + g * (g + c.k));  c.a2 = g * c.a1;  c.a3 = g * c.a2;
    return c;
}

float bandDb (int index, const Band& b, float hz, double sr) noexcept
{
    if (std::abs (b.db) < 0.005f) return 0.0f;
    const auto c = makeBand (index, b, sr);
    const float w = (float) std::tan (3.14159265358979 * std::min ((double) hz, sr * 0.499) / sr) / c.g;      // s = j w
    // H = m0 + (m1 s + m2) / (s^2 + k s + 1)
    const float dr = 1.0f - w * w, di = c.k * w, nr = c.m0 * dr + c.m2, ni = c.m0 * di + c.m1 * w;
    return 10.0f * std::log10 ((nr * nr + ni * ni) / std::max (dr * dr + di * di, 1.0e-12f) + 1.0e-12f);
}

float eqDb (const Bands& b, float hz, double sr) noexcept
{
    float s = 0;
    for (int i = 0; i < kBands; ++i) s += bandDb (i, b[(size_t) i], hz, sr);
    return s;
}

std::array<float, kBands> matchGains (const Curve& mix, int target, Bands bands, double sr) noexcept
{
    const auto dev = deviation (mix, target);
    std::array<float, kBands> x {};
    for (int pass = 0; pass < 4; ++pass)                 // Gauss-Newton: la campana cambia un poco de forma con la ganancia
    {
        for (int i = 0; i < kBands; ++i) bands[(size_t) i].db = x[(size_t) i];
        double M[kBands][kBands + 1] {};
        for (int p = 0; p < kPoints; ++p)
        {
            const float f = pointHz (p);
            if (f < 32.0f || f > 14000.0f) continue;
            double d[kBands];
            for (int i = 0; i < kBands; ++i)
            {
                auto b = bands[(size_t) i]; const float g = std::abs (b.db) < 0.5f ? 1.0f : b.db;
                b.db = g;  d[i] = bandDb (i, b, f, sr) / g;
            }
            const double want = -std::clamp (dev[(size_t) p], -12.0f, 12.0f);
            for (int i = 0; i < kBands; ++i) { for (int j = 0; j < kBands; ++j) M[i][j] += d[i] * d[j]; M[i][kBands] += d[i] * want; }
        }
        for (int i = 0; i < kBands; ++i) M[i][i] += 1.2;   // regularización: evita bandas vecinas peleando entre sí
        for (int c = 0; c < kBands; ++c)
        {
            int best = c;  for (int r = c + 1; r < kBands; ++r) if (std::abs (M[r][c]) > std::abs (M[best][c])) best = r;
            std::swap (M[c], M[best]);
            for (int r = 0; r < kBands; ++r) if (r != c) { const double k = M[r][c] / M[c][c]; for (int j = c; j <= kBands; ++j) M[r][j] -= k * M[c][j]; }
        }
        for (int i = 0; i < kBands; ++i) x[(size_t) i] = std::clamp ((float) (M[i][kBands] / M[i][i]), -6.0f, 6.0f);
    }
    for (auto& v : x) v = std::round (v * 10.0f) / 10.0f;
    return x;
}

//============================================================================== Veredicto
Judgement judge (const Curve& dev, int device, const StereoInfo& st) noexcept
{
    //                                   Studio Car   Phone  TV    China  Laptop Club    cuánto molesta cada problema en cada equipo
    static constexpr float sub[]      {  .8f,  1.2f,  .35f, 1.1f, 1.3f,  .5f,  1.4f };   // sub: distorsiona o satura la sala
    static constexpr float bass[]     {  .9f,  1.3f,  .4f,  1.0f, 1.3f,  .5f,  1.2f };
    static constexpr float gone[]     {  .6f,  .7f,  1.0f,  .9f,  .8f,  1.0f,  .9f };    // falta cuerpo donde el equipo todavía suena
    static constexpr float mud[]      {  .9f,  1.1f,  .8f,  1.2f, 1.1f,  .9f,   .9f };
    static constexpr float harsh[]    {  1.0f, 1.1f, 1.45f, 1.0f, 1.3f, 1.35f, 1.1f };
    static constexpr float vocal[]    {  1.0f, 1.2f,  .9f,  1.2f, 1.0f, 1.0f,  1.1f };
    static constexpr float air[]      {  .8f,  .7f,  1.0f,  .6f,  .8f,  1.0f,   .6f };
    static constexpr float monoSum[]  {  0,    .3f,  1.0f,  .4f,  1.4f,  .7f,   .9f };
    static constexpr float cut[]      {  35,   40,   480,   150,  75,    330,   35 };    // corte grave aproximado del equipo
    const auto d = (size_t) std::clamp (device, 0, kDevices - 1);

    Finding f[10]; int n = 0;
    auto add = [&] (Issue i, float sev, float amount, float hz) { if (sev > 0 && n < 10) f[n++] = { i, sev, amount, hz }; };
    auto peakHz = [&] (float lo, float hi, float sign)
    { float best = -99, at = lo; for (int i = 0; i < kPoints; ++i) if (const float h = pointHz (i); h >= lo && h <= hi && sign * dev[(size_t) i] > best) { best = sign * dev[(size_t) i]; at = h; } return at; };
    auto mean = [&] (float lo, float hi) { return bandMean (dev, lo, hi); };

    const float s = mean (30, 58), b = mean (60, 125), lm = mean (180, 480), m = mean (500, 1500), h = mean (2200, 4800), a = mean (8000, 13500);
    const float edge = cut[d], body = mean (std::max (edge * 1.05f, 50.0f), std::max (edge * 2.2f, 110.0f));
    add (Issue::subHot,       (s - 1.5f) * sub[d],    s, peakHz (30, 58, 1));
    add (Issue::bassHot,      (b - 1.0f) * bass[d],   b, peakHz (60, 125, 1));
    add (Issue::bassGone,     (-body - 1.0f) * gone[d], body, edge);
    add (Issue::mud,          (lm - 1.0f) * mud[d],   lm, peakHz (180, 480, 1));
    if (edge < 200) add (Issue::thinLowMid, (-lm - 1.5f) * 0.9f, lm, peakHz (180, 480, -1));
    add (Issue::harsh,        (h - 1.0f) * harsh[d],  h, peakHz (2200, 4800, 1));
    add (Issue::vocalsBuried, (-0.5f * (m + h) - 1.0f) * vocal[d], 0.5f * (m + h), peakHz (900, 4000, -1));
    add (Issue::airHot,       (a - 2.0f) * air[d],    a, peakHz (8000, 13500, 1));
    add (Issue::dull,         (-a - 2.5f) * air[d],   a, peakHz (8000, 13500, -1));
    add (Issue::monoLoss,     (st.sidePercent - 32.0f) * 0.2f * monoSum[d], st.sidePercent, 0);
    if (n < 10) add (Issue::wideLows, (st.lowSidePercent - 18.0f) * 0.22f * (d == 6 || d == 4 || d == 1 ? 1.0f : 0.5f), st.lowSidePercent, 150);

    std::sort (f, f + n, [] (const Finding& x, const Finding& y) { return x.severity > y.severity; });
    Judgement j;
    if (n > 0) j.first = f[0];
    if (n > 1 && f[1].severity > 1.0f) j.second = f[1];
    const float total = j.first.severity + 0.35f * j.second.severity;
    j.verdict = total < 2.2f ? Verdict::good : total < 4.5f ? Verdict::close : Verdict::bad;
    return j;
}
} // namespace street
