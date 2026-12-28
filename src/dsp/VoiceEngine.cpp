#include "VoiceEngine.h"

namespace vox
{
namespace
{
constexpr float tau = 6.283185307f;
/** Corrección de los saltos del diente de sierra: quita la mayor parte del aliasing. */
inline float blep (float t, float dt) noexcept
{
    if (t < dt)        { t /= dt;            return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float saw (float p, float dt) noexcept { return 2.0f * p - 1.0f - blep (p, dt); }
inline float wrap (float p) noexcept { return p >= 1.0f ? p - 1.0f : p; }
}

void VoiceEngine::prepare (double r) noexcept { sr = r; reset(); }

void VoiceEngine::reset() noexcept
{
    seed = 0x51ed27u;
    for (auto& slot : osc) for (auto& o : slot) { o.phase = 0.5f + 0.5f * noise(); o.phase2 = 0.5f + 0.5f * noise(); o.lfo = 0.5f + 0.5f * noise(); o.lfoInc = (float) ((0.13 + 0.11 * (0.5 + 0.5 * noise())) / sr); }
    note.fill (48);  target.fill (48);  level.fill (0);  goal.fill (0);  alive.fill (false);  unison.fill (0);  unison[0] = 1;
    for (auto& d : delay) d.fill (0);
    write = 0;  chorusPhase = 0;  chorusMix = 0;  chordCount = 0;
}

void VoiceEngine::setNotes (const int* chord, int count, float lead) noexcept
{
    chordCount = std::clamp (count, 0, 4);
    if (chordCount == 0) return;
    target[kBass] = (float) chord[0];
    for (int i = 0; i < 4; ++i) if (i < chordCount) target[(size_t) (kChord + i)] = (float) chord[i];
    if (lead > 0) { target[kLead] = lead; target[kOctDown] = lead - 12; target[kOctUp] = lead + 12; }
    // una nota que estaba en silencio empieza ya afinada; las que suenan se deslizan
    for (size_t s = 0; s < kSlots; ++s) if (! alive[s]) note[s] = target[s];
}

void VoiceEngine::render (float* L, float* R, int n, const CarrierSettings& s) noexcept
{
    std::fill_n (L, n, 0.0f);  std::fill_n (R, n, 0.0f);
    const float dt = (float) n / (float) sr, kFast = 1.0f - std::exp (-dt / 0.018f), kGlide = 1.0f - std::exp (-dt / 0.016f);

    // Niveles de cada capa
    const float chordLevel = s.harmony ? 0.26f + 0.44f * s.amount : 0.0f;
    goal.fill (0);
    if (chordCount > 0)
    {
        goal[kLead] = 1.0f;
        goal[kBass] = s.mode == Mode::thick ? 0.55f : 0.32f;
        for (int i = 0; i < chordCount; ++i) goal[(size_t) (kChord + i)] = chordLevel * (i == 0 ? 0.7f : 1.0f);
        if (s.octave) { goal[kOctDown] = s.mode == Mode::glass ? 0.35f : 0.75f; goal[kOctUp] = s.mode == Mode::glass ? 0.55f : 0.18f; }
    }
    for (int m = 0; m < 3; ++m) shape[(size_t) m] += kFast * ((m == (int) s.mode ? 1.0f : 0.0f) - shape[(size_t) m]);
    for (int u = 0; u < kUnison; ++u) unison[(size_t) u] += kFast * ((u < s.voices ? 1.0f : 0.0f) - unison[(size_t) u]);
    float active = 0;  for (float u : unison) active += u;
    const float norm = 1.0f / std::sqrt (std::max (1.0f, active));

    const float detune = 0.055f * shape[0] + 0.085f * shape[1] + 0.13f * shape[2];            // semitonos en la voz más abierta
    const float pulse = 0.55f * shape[0] + 0.10f * shape[1] + 0.22f * shape[2], width = 0.32f * shape[0] + 0.5f * shape[1] + 0.42f * shape[2];
    const float shimmer = 0.42f * shape[1], sub = 0.50f * shape[2] + 0.12f * shape[0];
    static constexpr float place[4][4] { { 0, 0, 0, 0 }, { -1, 1, 0, 0 }, { -1, 1, 0, 0 }, { -1, 1, -0.38f, 0.38f } };
    const int layout = std::clamp (s.voices, 1, 4) - 1;
    const float invSr = 1.0f / (float) sr;

    for (size_t k = 0; k < kSlots; ++k)
    {
        const float from = level[k];
        level[k] += kFast * (goal[k] - level[k]);
        if (goal[k] == 0.0f && level[k] < 1.0e-4f) { level[k] = 0; alive[k] = false; continue; }
        alive[k] = true;
        note[k] += kGlide * (target[k] - note[k]);
        for (int u = 0; u < kUnison; ++u)
        {
            const float g = unison[(size_t) u] * norm;
            if (g < 1.0e-4f) continue;
            auto& o = osc[k][(size_t) u];
            const float where = place[layout][u];
            o.lfo = wrap (o.lfo + o.lfoInc * (float) n);
            const float semis = note[k] + detune * where + 0.028f * s.drift * std::sin (tau * o.lfo);
            const float inc = std::min (0.45f, 440.0f * std::exp2 ((semis - 69.0f) / 12.0f) * invSr);
            const float spread = k == kBass || k == kOctDown ? 0.25f : 0.8f, side = std::clamp (where * spread + (k >= kChord && k < kChord + 4 ? 0.22f * ((k & 1) ? 1.0f : -1.0f) : 0.0f), -1.0f, 1.0f);
            const float gl = g * std::sqrt (0.5f * (1.0f - side)), gr = g * std::sqrt (0.5f * (1.0f + side));
            float p = o.phase, q = o.phase2, lv = from;
            const float lvStep = (level[k] - from) / (float) n, inc2 = std::min (0.45f, inc * 2.0f), incSub = inc * 0.5f;
            for (int i = 0; i < n; ++i)
            {
                float p2 = p + width;  p2 = wrap (p2);
                const float a = saw (p, inc);
                float v = a + pulse * (a - saw (p2, inc));
                if (shimmer > 0.01f) { float w = wrap (p + p); v += shimmer * saw (w, inc2); }
                if (sub > 0.01f)     { const float t = 4.0f * std::abs (q - 0.5f) - 1.0f; v += sub * t * (1.5f - 0.5f * t * t); }
                p = wrap (p + inc);  q = wrap (q + incSub);
                lv += lvStep;
                L[i] += v * lv * gl;  R[i] += v * lv * gr;
            }
            o.phase = p;  o.phase2 = q;
        }
    }

    // CHORUS: dos lecturas moduladas en contrafase
    const float mixTo = s.chorus ? 0.55f : 0.0f;
    const float base = (float) (0.0095 * sr), depth = (float) (0.0024 * sr), step = 0.42f * invSr;
    const bool active2 = mixTo > 0 || chorusMix > 1.0e-4f;
    const float kMix = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));
    for (int i = 0; i < n; ++i)
    {
        delay[0][(size_t) write] = L[i];  delay[1][(size_t) write] = R[i];
        if (active2)
        {
            chorusMix += kMix * (mixTo - chorusMix);
            chorusPhase = wrap (chorusPhase + step);
            // onda triangular redondeada: mismo barrido que un seno, sin llamar a sin() por muestra
            const float t = 4.0f * std::abs (chorusPhase - 0.5f) - 1.0f, m = t * (1.5f - 0.5f * t * t);
            auto tap = [&] (int c, float d) { const float pos = (float) write - d; const int i0 = (int) std::floor (pos); const float u = pos - (float) i0;
                const auto& b = delay[(size_t) c]; return b[(size_t) (i0 & (kDelay - 1))] * (1 - u) + b[(size_t) ((i0 + 1) & (kDelay - 1))] * u; };
            const float wl = tap (0, base + depth * m) - 0.35f * tap (1, base * 1.55f - depth * m), wr = tap (1, base - depth * m) - 0.35f * tap (0, base * 1.55f + depth * m);
            L[i] = L[i] * (1.0f - 0.25f * chorusMix) + chorusMix * wl;  R[i] = R[i] * (1.0f - 0.25f * chorusMix) + chorusMix * wr;
        }
        write = (write + 1) & (kDelay - 1);
    }
}
} // namespace vox
