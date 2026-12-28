#include "FormantGlue.h"

namespace vox
{
FormantGlue::Coef FormantGlue::shelf (float hz, float db, bool isHigh) const noexcept
{
    Coef c;  const float A = std::pow (10.0f, db / 40.0f);  float g = std::tan (3.14159265f * std::min (hz, (float) sr * 0.45f) / (float) sr);
    c.k = 1.35f;
    if (isHigh) { g *= std::sqrt (A); c.m0 = A * A; c.m1 = c.k * (1 - A) * A; c.m2 = 1 - A * A; } else { g /= std::sqrt (A); c.m1 = c.k * (A - 1); c.m2 = A * A - 1; }
    c.a1 = 1 / (1 + g * (g + c.k));  c.a2 = g * c.a1;  c.a3 = g * c.a2;
    return c;
}
FormantGlue::Coef FormantGlue::bell (float hz, float db, float q) const noexcept
{
    Coef c;  const float A = std::pow (10.0f, db / 40.0f), g = std::tan (3.14159265f * std::min (hz, (float) sr * 0.45f) / (float) sr);
    c.k = 1 / (q * A);  c.m1 = c.k * (A * A - 1);  c.a1 = 1 / (1 + g * (g + c.k));  c.a2 = g * c.a1;  c.a3 = g * c.a2;
    return c;
}
void FormantGlue::prepare (double r) noexcept
{
    sr = r;
    const float g = std::tan (3.14159265f * std::min (3800.0f, (float) sr * 0.4f) / (float) sr);     // paso banda puro
    harsh = {};  harsh.k = 1.25f;  harsh.m0 = 0;  harsh.m1 = harsh.k;  harsh.a1 = 1 / (1 + g * (g + harsh.k));  harsh.a2 = g * harsh.a1;  harsh.a3 = g * harsh.a2;
    reset();
}
void FormantGlue::reset() noexcept
{
    st = {};  last = {};  lastF = {};  envelope = 0;  comp = 1;  harshEnv = fullEnv = 0;  toneNow = 9;
}

/** ln(cosh(x)) sin desbordar: la antiderivada de tanh. */
static float logCosh (float x) noexcept { const float a = std::abs (x); return a + std::log1p (std::exp (-2.0f * a)) - 0.69314718f; }

void FormantGlue::process (float* L, float* R, int n, float tone, float glue) noexcept
{
    const float k = 1.0f - std::exp (-(float) n / (0.02f * (float) sr));
    if (toneNow > 8) { toneNow = tone; glueNow = glue; low = shelf (260, -3.5f * tone, false); high = shelf (2900, 5.0f * tone, true); body = bell (220, 1.5f + 1.8f * glue, 0.8f); }
    else if (std::abs (tone - toneNow) + std::abs (glue - glueNow) > 1.0e-4f)
    {
        toneNow += k * (tone - toneNow);  glueNow += k * (glue - glueNow);
        low = shelf (260, -3.5f * toneNow, false);  high = shelf (2900, 5.0f * toneNow, true);  body = bell (220, 1.5f + 1.8f * glueNow, 0.8f);
    }
    const float drive = 1.15f + 2.2f * glueNow, makeup = 1.0f / std::pow (drive, 0.62f);
    const float threshold = dbToGain (-15.0f - 9.0f * glueNow), slope = 1.0f - 1.0f / (1.8f + 3.7f * glueNow);
    const float att = onePole (sr, 0.0025), rel = onePole (sr, 0.075), kh = onePole (sr, 0.012);
    const float push = dbToGain (2.0f + 6.0f * glueNow);
    float* ch[2] { L, R };
    for (int i = 0; i < n; ++i)
    {
        float x[2], h[2];
        for (int c = 0; c < 2; ++c)
        {
            auto& s = st[(size_t) c];
            x[c] = run (high, s[1], run (body, s[2], run (low, s[0], ch[c][i])));
            h[c] = run (harsh, s[3], x[c]);
        }
        // dureza: cuánto pesa la zona de 3.8 kHz frente al total
        harshEnv += kh * (std::abs (h[0]) + std::abs (h[1]) - harshEnv);  fullEnv += kh * (std::abs (x[0]) + std::abs (x[1]) - fullEnv);
        const float over = harshEnv / (fullEnv + 1.0e-5f) - 0.42f, cut = over > 0 ? std::min (0.5f, over * 1.6f) : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            const float v = (x[c] - cut * h[c]) * drive, F = logCosh (v), d = v - last[(size_t) c];
            x[c] = (std::abs (d) > 1.0e-3f ? (F - lastF[(size_t) c]) / d : std::tanh (0.5f * (v + last[(size_t) c]))) * makeup;
            last[(size_t) c] = v;  lastF[(size_t) c] = F;
        }
        const float p = std::max (std::abs (x[0]), std::abs (x[1]));
        envelope += (p > envelope ? att : rel) * (p - envelope);
        comp = envelope > threshold ? std::pow (threshold / envelope, slope) : 1.0f;
        L[i] = x[0] * comp * push;  R[i] = x[1] * comp * push;
    }
}
} // namespace vox
