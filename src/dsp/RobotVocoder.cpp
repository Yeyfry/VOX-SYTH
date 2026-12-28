#include "RobotVocoder.h"

namespace vox
{
namespace
{
struct Character { float low, high, q, attackMs, releaseMs, whiten, consonants, noise, tilt; };
//                                  graves  agudos  Q     ataque caída  blanqueo conson. ruido  inclinación dB/oct
constexpr Character characters[] { { 125,   8200,  0.92f, 1.0f,  16,    0.62f,   0.62f,  0.10f,  0.4f },     // TALK: rápido y nítido
                                   { 120,  10800,  0.95f, 2.5f,  58,    0.70f,   0.42f,  0.05f,  0.9f },     // GLASS: brillante, con cola
                                   {  95,   7600,  0.80f, 2.0f,  30,    0.55f,   0.40f,  0.08f, -0.5f } };   // THICK: bandas anchas y cuerpo
}

void RobotVocoder::prepare (double r) noexcept { sr = r; design (current); reset(); }

void RobotVocoder::reset() noexcept
{
    voiceState = {};  carrierState = {};
    env.fill (0);  smooth.fill (0);  power.fill (0);  gain.fill (0);  gainStep.fill (0);  shown.fill (0);
    hp1 = hp2 = noiseHp = sibilance = 0;  control = 0;
}

void RobotVocoder::design (Mode m) noexcept
{
    current = m;
    const auto& c = characters[(int) m];
    bands = bandsFor (m);
    const float top = std::min (c.high, (float) sr * 0.44f), ratio = std::pow (top / c.low, 1.0f / (float) (bands - 1));
    perOctave = 1.0f / std::log2 (ratio);
    const float q = c.q * std::sqrt (ratio) / (ratio - 1.0f);
    for (int b = 0; b < kMaxBands; ++b)
    {
        const auto i = (size_t) b;
        const bool used = b < bands;
        const float hz = c.low * std::pow (ratio, (float) std::min (b, bands - 1)), g = std::tan (3.14159265f * std::min (hz, (float) sr * 0.45f) / (float) sr);
        f.k[i] = 1.0f / q;  f.a1[i] = 1.0f / (1.0f + g * (g + f.k[i]));  f.a2[i] = g * f.a1[i];  f.a3[i] = g * f.a2[i];
        // una envolvente no puede ser más rápida que su propia banda, o se oye como zumbido
        attack[i]  = onePole (sr, std::max (c.attackMs * 0.001f, 0.55f / hz));
        release[i] = onePole (sr, std::max (c.releaseMs * 0.001f, 2.2f / hz));
        smoothK[i] = onePole (sr, std::max (0.0012f, 0.45f / hz));
        weight[i]  = used ? dbToGain (c.tilt * std::log2 (hz / 900.0f)) : 0.0f;
    }
    whiten = c.whiten;  consonants = c.consonants;  noiseMix = c.noise;
    powerK = onePole (sr, 0.022);
    hpK = 1.0f - std::exp (-6.2831853f * 4200.0f / (float) sr);
}

void RobotVocoder::process (const float* voice, float* L, float* R, int n, Mode mode, float shift) noexcept
{
    constexpr int step = 8;
    wanted = mode;
    const float fadeStep = 1.0f / (0.012f * (float) sr);
    const float slope = 1.0f - std::exp (-(float) step / (0.0025f * (float) sr));
    auto band = [] (const Filter& flt, State& st, float x, float* out) noexcept
    {
        for (int b = 0; b < kMaxBands; ++b)
        {
            const float v3 = x - st.s2[(size_t) b], v1 = flt.a1[(size_t) b] * st.s1[(size_t) b] + flt.a2[(size_t) b] * v3, v2 = st.s2[(size_t) b] + flt.a2[(size_t) b] * st.s1[(size_t) b] + flt.a3[(size_t) b] * v3;
            st.s1[(size_t) b] = 2.0f * v1 - st.s1[(size_t) b];  st.s2[(size_t) b] = 2.0f * v2 - st.s2[(size_t) b];
            out[b] = flt.k[(size_t) b] * v1;
        }
    };
    auto bandAgain = [] (const Filter& flt, State& st, float* io) noexcept
    {
        for (int b = 0; b < kMaxBands; ++b)
        {
            const float v3 = io[b] - st.s2[(size_t) b], v1 = flt.a1[(size_t) b] * st.s1[(size_t) b] + flt.a2[(size_t) b] * v3, v2 = st.s2[(size_t) b] + flt.a2[(size_t) b] * st.s1[(size_t) b] + flt.a3[(size_t) b] * v3;
            st.s1[(size_t) b] = 2.0f * v1 - st.s1[(size_t) b];  st.s2[(size_t) b] = 2.0f * v2 - st.s2[(size_t) b];
            io[b] = flt.k[(size_t) b] * v1;
        }
    };
    alignas (32) float m[kMaxBands], cl[kMaxBands], cr[kMaxBands];
    for (int i = 0; i < n; ++i)
    {
        // el cambio de MODE baja a cero, rediseña el banco y vuelve: 24 ms, sin clic
        if (wanted != current) { fadeNow -= fadeStep; if (fadeNow <= 0) { fadeNow = 0; design (wanted); voiceState = {}; carrierState = {}; env.fill (0); smooth.fill (0); power.fill (0); gain.fill (0); gainStep.fill (0); } }
        else if (fadeNow < 1) fadeNow = std::min (1.0f, fadeNow + fadeStep);

        const float x = voice[i];
        seed ^= seed << 13;  seed ^= seed >> 17;  seed ^= seed << 5;
        const float white = (float) (int32_t) seed * 4.6566129e-10f;
        noiseHp += hpK * (white - noiseHp);
        const float nz = (white - noiseHp) * noiseMix;

        band (f, voiceState[0], x, m);              bandAgain (f, voiceState[1], m);
        band (f, carrierState[0][0], L[i] + nz, cl); bandAgain (f, carrierState[0][1], cl);
        band (f, carrierState[1][0], R[i] + nz, cr); bandAgain (f, carrierState[1][1], cr);

        for (int b = 0; b < kMaxBands; ++b)
        {
            const auto j = (size_t) b;
            const float a = std::abs (m[b]), d = a - env[j];
            env[j] += (d > 0 ? attack[j] : release[j]) * d;
            smooth[j] += smoothK[j] * (env[j] - smooth[j]);
            power[j] += powerK * (0.5f * (cl[b] * cl[b] + cr[b] * cr[b]) - power[j]);
        }
        if (--control < 0)
        {
            control = step - 1;
            const float move = shift * perOctave;
            for (int b = 0; b < bands; ++b)
            {
                const float src = std::clamp ((float) b - move, 0.0f, (float) (bands - 1));
                const int i0 = std::min ((int) src, bands - 2);  const float u = src - (float) i0;
                float e = smooth[(size_t) i0] * (1 - u) + smooth[(size_t) i0 + 1] * u;
                if ((float) b - move < -0.5f || (float) b - move > (float) bands - 0.5f) e *= 0.5f;
                const float carrier = std::sqrt (power[(size_t) b]) + 1.0e-4f;
                const float g = std::min (24.0f, 1.9f * weight[(size_t) b] * e * std::pow (carrier, -whiten) * 0.42f);
                gainStep[(size_t) b] = slope * (g - gain[(size_t) b]) / (float) step;
                shown[(size_t) b] = e;
            }
        }
        float sl = 0, sr_ = 0;
        for (int b = 0; b < kMaxBands; ++b) { gain[(size_t) b] += gainStep[(size_t) b]; sl += gain[(size_t) b] * cl[b]; sr_ += gain[(size_t) b] * cr[b]; }

        // Consonantes: las eses y las tes pasan casi directas, o la letra se pierde
        hp1 += hpK * (x - hp1);  const float h1 = x - hp1;  hp2 += hpK * (h1 - hp2);
        const float h = (h1 - hp2) * consonants;
        L[i] = (sl + h) * fadeNow;  R[i] = (sr_ + h) * fadeNow;
    }
}
} // namespace vox
