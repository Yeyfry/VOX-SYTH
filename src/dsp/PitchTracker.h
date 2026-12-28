#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace vox
{
/** Altura de la voz cantada (70-700 Hz) por autocorrelación normalizada sobre la señal diezmada. Coste fijo, sin reservas. */
class PitchTracker
{
public:
    void prepare (double sampleRate) noexcept
    {
        factor = std::max (1, (int) std::lround (sampleRate / 12000.0));
        rate = (float) (sampleRate / factor);
        k = 1.0f - std::exp (-6.2831853f * 1000.0f / (float) sampleRate);
        reset();
    }
    void reset() noexcept { ring.fill (0);  z1 = z2 = z3 = 0;  pos = count = since = 0;  midi = 0;  voicedFor = 0;  isVoiced = false; }
    void push (const float* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            z1 += k * (x[i] - z1);  z2 += k * (z1 - z2);  z3 += k * (z2 - z3);
            if (++count < factor) continue;
            count = 0;
            ring[(size_t) pos] = z3;  pos = (pos + 1) & (size - 1);
            if (++since >= hop) { since = 0; estimate(); }
        }
    }
    bool  voiced() const noexcept { return isVoiced; }
    float note() const noexcept   { return midi; }

private:
    void estimate() noexcept
    {
        constexpr int window = 360, lagMax = 172;
        std::array<float, window + lagMax> x;
        for (int i = 0; i < window + lagMax; ++i) x[(size_t) i] = ring[(size_t) ((pos - window - lagMax + i + 2 * size) & (size - 1))];
        const int lagMin = (int) (rate / 860.0f);
        float e0 = 0; for (int i = 0; i < window; ++i) e0 += x[(size_t) (i + lagMax)] * x[(size_t) (i + lagMax)];
        if (e0 / window < 1.0e-6f) { miss(); return; }
        std::array<float, lagMax + 1> r {};
        float e1 = 0; for (int i = 0; i < window; ++i) { const float v = x[(size_t) (i + lagMax - lagMin + 1)]; e1 += v * v; }
        float best = 0;
        for (int l = lagMin; l <= lagMax; ++l)
        {
            const float in = x[(size_t) (lagMax - l)], out = x[(size_t) (lagMax - l + window)];
            e1 += in * in - out * out;
            float s = 0;
            const float* a = &x[(size_t) lagMax]; const float* b = &x[(size_t) (lagMax - l)];
            for (int i = 0; i < window; ++i) s += a[i] * b[i];
            r[(size_t) l] = 2.0f * s / (e0 + std::max (e1, 0.0f) + 1.0e-9f);
            best = std::max (best, r[(size_t) l]);
        }
        if (best < 0.72f) { miss(); return; }
        for (int l = lagMin + 1; l < lagMax; ++l)                    // el primer pico alto evita saltar una octava abajo
            if (r[(size_t) l] > 0.88f * best && r[(size_t) l] >= r[(size_t) l - 1] && r[(size_t) l] > r[(size_t) l + 1])
            {
                const float a = r[(size_t) l - 1], b = r[(size_t) l], c = r[(size_t) l + 1], off = 0.5f * (a - c) / (a - 2 * b + c - 1.0e-9f);
                const float m = 69.0f + 12.0f * std::log2 (rate / ((float) l + off) / 440.0f);
                if (++voicedFor >= 2 || ! isVoiced) { midi = isVoiced && std::abs (m - midi) < 1.5f ? midi + 0.6f * (m - midi) : m; isVoiced = voicedFor >= 2; }
                return;
            }
        miss();
    }
    void miss() noexcept { voicedFor = std::max (0, voicedFor - 1); if (voicedFor == 0) isVoiced = false; voicedFor = std::min (voicedFor, 4); }

    static constexpr int size = 1024, hop = 96;
    std::array<float, size> ring {};
    int factor = 4, pos = 0, count = 0, since = 0, voicedFor = 0;
    float rate = 12000, k = 0.1f, z1 = 0, z2 = 0, z3 = 0, midi = 0;
    bool isVoiced = false;
};
} // namespace vox
