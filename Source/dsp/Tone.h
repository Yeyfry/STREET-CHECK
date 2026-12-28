#pragma once
#include <array>
#include <cmath>
#include <algorithm>

/*  Balance tonal: rejilla de frecuencias, curvas objetivo, veredicto de traducción y ajuste automático de EQ.
    Funciones puras: ni hilos ni JUCE, así se prueban solas.                                                     */
namespace street
{
constexpr int kPoints = 96, kBands = 5, kDevices = 7;
using Curve = std::array<float, kPoints>;

inline float pointHz (int i) noexcept { return 20.0f * std::pow (1000.0f, (float) i / (float) (kPoints - 1)); }
inline float hzToX (float hz) noexcept { return std::log (std::max (hz, 1.0f) / 20.0f) / std::log (1000.0f); }

struct Pt { float hz, db; };
/** Interpola en log-frecuencia una tabla ordenada. */
template <size_t N> float tableDb (const std::array<Pt, N>& t, float hz) noexcept
{
    if (hz <= t.front().hz) return t.front().db;
    for (size_t i = 1; i < N; ++i)
        if (hz <= t[i].hz)
        {
            float u = std::log (hz / t[i - 1].hz) / std::log (t[i].hz / t[i - 1].hz);
            u = u * u * (3.0f - 2.0f * u) * 0.4f + u * 0.6f;
            return t[i - 1].db + (t[i].db - t[i - 1].db) * u;
        }
    return t.back().db;
}

//============================================================================== Objetivos (nivel por tercio de octava)
constexpr const char* targetNames[] { "Urban", "Pop", "Acoustic" };
float targetDb (int which, float hz) noexcept;
/** Ancho de la franja aceptable alrededor del objetivo. */
float toleranceDb (float hz) noexcept;
/** Diferencia mezcla - objetivo con el nivel global igualado. */
Curve deviation (const Curve& mixDb, int target) noexcept;
float matchPercent (const Curve& dev) noexcept;
float bandMean (const Curve&, float lo, float hi) noexcept;

//============================================================================== EQ de 5 bandas
struct Band { float hz = 1000, db = 0, q = 1; };
using Bands = std::array<Band, kBands>;             // 0 = shelf grave, 1-3 = campana, 4 = shelf agudo
struct SvfCoef { float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, g = 1, k = 1; };
SvfCoef makeBand (int index, const Band&, double sampleRate) noexcept;
float bandDb (int index, const Band&, float hz, double sampleRate) noexcept;
float eqDb (const Bands&, float hz, double sampleRate) noexcept;
/** Ganancias (máx. ±6 dB) que acercan la mezcla sin EQ al objetivo, con las frecuencias y Q actuales. */
std::array<float, kBands> matchGains (const Curve& mixPreDb, int target, Bands, double sampleRate) noexcept;

//============================================================================== Veredicto
enum class Issue { none, subHot, bassHot, bassGone, mud, thinLowMid, harsh, vocalsBuried, airHot, dull, monoLoss, wideLows };
struct Finding { Issue issue = Issue::none; float severity = 0, amount = 0, hz = 0; };
enum class Verdict { listening, good, close, bad };
struct Judgement { Verdict verdict = Verdict::listening; Finding first, second; };
struct StereoInfo { float sidePercent = 0, correlation = 1, lowSidePercent = 0; };
/** Qué pasará con esta mezcla en el dispositivo elegido. */
Judgement judge (const Curve& dev, int device, const StereoInfo&) noexcept;
} // namespace street
