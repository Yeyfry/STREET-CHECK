#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Devices.h"

/*  Ruido ambiente sintetizado en tiempo real: tráfico, sala y conversaciones. Nada de bucles grabados.
    La energía se concentra en graves y medios-graves, que es lo que de verdad tapa el ruido cotidiano;
    además cada equipo colorea el ruido según el lugar donde se escucha (cabina, salón, calle...).        */
namespace street
{
class AmbientNoise
{
public:
    enum Type { traffic, room, chat, numTypes };

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        fade.reset (sampleRate, 0.02);
        reset();
    }
    void reset() noexcept
    {
        rng = 0x1234567u;
        for (auto& p : pink) p = {};
        for (auto& v : voices) v = {};
        for (int i = 0; i < numVoices; ++i) { voices[i].f0 = 92.0f + 17.0f * (float) i; voices[i].left = (int) (sr * 0.05f * (float) i); voices[i].pan = 0.12f + 0.76f * (float) ((i * 5) % numVoices) / (float) (numVoices - 1); }
        for (auto& c : lp) c.fill (0.0f);
        for (auto& c : cars) c = {};
        cars[0].wait = (int) (sr * 0.7f);  cars[1].wait = (int) (sr * 3.1f);
        hum = engine = 0;  slow = 0;
        fade.setCurrentAndTargetValue (1.0f);
        current = -1;
    }

    /** Rellena L y R (los sobrescribe). */
    void render (float* L, float* R, int n, int type, const DriverModel& place) noexcept
    {
        if (current < 0) current = type;
        if (type != current && fade.getTargetValue() > 0.5f) fade.setTargetValue (0.0f);
        switch (current)
        {
            case traffic: renderTraffic (L, R, n); break;
            case room:    renderRoom (L, R, n);    break;
            default:      renderChat (L, R, n);    break;
        }
        // Lugar: corte de agudos (ventanas, distancia) y refuerzo de graves (cabina, sala)
        const float kc = coef (place.noiseCutHz), kb = coef (140.0f), kh = coef (26.0f);
        for (int i = 0; i < n; ++i)
        {
            const float g = fade.getNextValue();
            float* o[2] { L + i, R + i };
            for (int c = 0; c < 2; ++c)
            {
                auto& s = lp[c];
                s[10] += kc * (*o[c] - s[10]);  s[11] += kc * (s[10] - s[11]);
                s[12] += kb * (s[11] - s[12]);
                const float v = s[11] + place.noiseLow * s[12];
                s[13] += kh * (v - s[13]);  s[14] += kh * (v - s[13] - s[14]);           // sin subsónicos: solo gastarían margen
                *o[c] = (v - s[13] - s[14]) * g;
            }
        }
        if (type != current && ! fade.isSmoothing()) { current = type; fade.setTargetValue (1.0f); }
        if (type == current && fade.getTargetValue() < 0.5f) fade.setTargetValue (1.0f);
    }

private:
    static constexpr int numVoices = 9;
    static constexpr float tau = juce::MathConstants<float>::twoPi;
    float coef (float hz) const noexcept { return 1.0f - std::exp (-tau * juce::jmin (hz, sr * 0.4f) / sr); }
    float white() noexcept { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (int) rng * 4.6566129e-10f; }
    float uni() noexcept   { return 0.5f + 0.5f * white(); }

    struct Pink
    {
        float a = 0, b = 0, c = 0;
        float operator() (float w) noexcept { a = 0.99765f * a + w * 0.0990460f; b = 0.96300f * b + w * 0.2965164f; c = 0.57000f * c + w * 1.0526913f; return (a + b + c + w * 0.1848f) * 0.25f; }
    };
    struct Car { int wait = 0; float pos = 1, speed = 0, dir = 1, size = 1; };
    struct Band { float ic1 = 0, ic2 = 0; };
    struct Voice { float f0 = 120, ph = 0, amp = 0, target = 0, tilt = 0, breath = 0, pan = 0.5f; int left = 0; bool voiced = true; float f[3] { 500, 1500, 2500 }, ft[3] { 500, 1500, 2500 }; Band b[3]; };

    void renderTraffic (float* L, float* R, int n) noexcept
    {
        const float kr = coef (75.0f), kr2 = coef (130.0f), kt1 = coef (1100.0f), kt0 = coef (320.0f), inc = 27.5f / sr;
        for (auto& c : cars) if (c.pos >= 1.0f && c.wait <= 0) { c.pos = 0; c.speed = 1.0f / (sr * (2.6f + 3.2f * uni())); c.dir = uni() > 0.5f ? 1.0f : -1.0f; c.size = 0.5f + 0.8f * uni(); }
        for (int i = 0; i < n; ++i)
        {
            float passL = 0, passR = 0;
            for (auto& c : cars)
            {
                if (c.pos >= 1.0f) { --c.wait; continue; }
                c.pos += c.speed;
                if (c.pos >= 1.0f) { c.wait = (int) (sr * (1.0f + 5.0f * uni())); continue; }
                const float x = (c.pos - 0.5f) * 7.0f, near = c.size / (1.0f + x * x * 1.6f), p = 0.5f + 0.42f * c.dir * x / std::sqrt (1.0f + x * x);
                passL += near * (1.0f - p);  passR += near * p;
            }
            engine += inc * (1.0f + 0.02f * slow);  if (engine >= 1.0f) engine -= 1.0f;
            slow += 0.0002f * (white() * 30.0f - slow);
            const float motor = (std::sin (tau * engine) + 0.8f * std::sin (tau * 2.0f * engine + 0.7f) + 0.35f * std::sin (tau * 3.0f * engine)) * 0.03f;
            float* o[2] { L + i, R + i };  const float pass[2] { passL, passR };
            const float common = white();
            for (int c = 0; c < 2; ++c)
            {
                auto& s = lp[c];
                const float w = white(), low = 0.75f * common + 0.66f * w;
                s[0] += kr * (low - s[0]);  s[1] += kr2 * (s[0] - s[1]);                      // rodadura grave
                s[2] += kt1 * (w - s[2]);   s[3] += kt0 * (s[2] - s[3]);                      // neumáticos
                *o[c] = 2.1f * s[1] * (1.0f + 1.3f * pass[c]) + (s[2] - s[3]) * (0.10f + 0.80f * pass[c]) + 1.2f * s[3] * (0.16f + 0.9f * pass[c]) + 0.7f * motor;
            }
        }
    }

    void renderRoom (float* L, float* R, int n) noexcept
    {
        const float k1 = coef (190.0f), k2 = coef (850.0f), inc = 60.0f / sr;
        for (int i = 0; i < n; ++i)
        {
            hum += inc;  if (hum >= 1.0f) hum -= 1.0f;
            slow += 0.00005f * (white() * 60.0f - slow);
            const float h = 0.030f * std::sin (tau * 2.0f * hum) + 0.016f * std::sin (tau * hum) + 0.010f * std::sin (tau * 4.0f * hum + 1.0f), common = white();
            float* o[2] { L + i, R + i };
            for (int c = 0; c < 2; ++c)
            {
                auto& s = lp[c];
                const float p = pink[c] (0.55f * common + 0.8f * white());
                s[4] += k1 * (p - s[4]);  s[5] += k2 * (p - s[5]);  s[6] += k2 * (s[5] - s[6]);
                *o[c] = 0.25f * (1.0f * s[4] * (1.0f + 0.12f * slow) + 0.62f * s[6] + 0.04f * p) + h;
            }
        }
    }

    void renderChat (float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { const float p = pink[0] (white()) * 0.045f; L[i] = p; R[i] = 0.7f * p + 0.035f * pink[1] (white()); }
        const float ka = coef (14.0f), kf = coef (9.0f);
        for (auto& v : voices)
        {
            if (v.left <= 0) newSyllable (v);
            const int m = n;  v.left -= m;
            float a1[3], a2[3], a3[3], k[3];
            for (int b = 0; b < 3; ++b)
            {
                v.f[b] += (1.0f - std::pow (1.0f - kf, (float) m)) * (v.ft[b] - v.f[b]);
                const float g = std::tan (tau * 0.5f * juce::jmin (v.f[b], sr * 0.42f) / sr);
                k[b] = b == 0 ? 0.16f : 0.11f;  a1[b] = 1.0f / (1.0f + g * (g + k[b]));  a2[b] = g * a1[b];  a3[b] = g * a2[b];
            }
            const float inc = v.f0 / sr, gl = std::sqrt (1.0f - v.pan), gr = std::sqrt (v.pan);
            constexpr float level[3] { 1.0f, 0.55f, 0.28f };
            for (int i = 0; i < m; ++i)
            {
                v.amp += ka * (v.target - v.amp);
                v.ph += inc;  if (v.ph >= 1.0f) v.ph -= 1.0f;
                const float pulse = v.ph < 0.42f ? v.ph * v.ph * (0.42f - v.ph) * 34.0f - 0.18f : -0.18f;      // flujo glotal
                v.tilt += 0.35f * (pulse - v.tilt);
                const float x = (v.voiced ? (pulse - 0.55f * v.tilt) * 2.4f + 0.05f * white() : 0.30f * white()) * v.amp;
                float y = 0;
                for (int b = 0; b < 3; ++b)
                {
                    auto& s = v.b[b];
                    const float v3 = x - s.ic2, v1 = a1[b] * s.ic1 + a2[b] * v3, v2 = s.ic2 + a2[b] * s.ic1 + a3[b] * v3;
                    s.ic1 = 2.0f * v1 - s.ic1;  s.ic2 = 2.0f * v2 - s.ic2;
                    y += level[b] * k[b] * v1;
                }
                L[i] += y * gl * 1.65f;  R[i] += y * gr * 1.65f;
            }
        }
    }

    void newSyllable (Voice& v) noexcept
    {
        static constexpr float vowels[6][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 390, 1990, 2550 }, { 570, 840, 2410 }, { 440, 1020, 2240 }, { 300, 870, 2240 } };
        const float r = uni();
        const bool pause = r < 0.16f;
        v.voiced = r < 0.86f;
        v.target = pause ? 0.0f : (v.voiced ? 0.45f + 0.75f * uni() : 0.35f);
        const auto& t = vowels[juce::jlimit (0, 5, (int) (uni() * 6.0f))];
        const float scale = 0.92f + 0.3f * (v.f0 - 90.0f) / 150.0f;
        for (int b = 0; b < 3; ++b) v.ft[b] = (v.voiced ? t[b] : 1700.0f + 1500.0f * (float) b) * scale;
        v.f0 = juce::jlimit (85.0f, 250.0f, v.f0 * (1.0f + 0.09f * white()));
        v.left += (int) (sr * (pause ? 0.25f + 0.7f * uni() : v.voiced ? 0.11f + 0.16f * uni() : 0.05f + 0.05f * uni()));
    }

    float sr = 48000;
    juce::uint32 rng = 1;
    Pink pink[2];
    std::array<float, 15> lp[2] {};
    Car cars[2];
    Voice voices[numVoices];
    float hum = 0, engine = 0, slow = 0;
    juce::SmoothedValue<float> fade { 1.0f };
    int current = -1;
};
} // namespace street
