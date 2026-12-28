#pragma once
/*  Señales de prueba sintéticas: un beat con acordes conocidos y una voz con vocales, consonantes y melodía. */
#include "../src/dsp/Chords.h"
#include <cmath>
#include <random>
#include <vector>

namespace signals
{
constexpr double tau = 6.283185307179586;
inline double hz (double midi) { return 440.0 * std::exp2 ((midi - 69) / 12); }

struct BeatSpec { double bpm = 128, sr = 44100, seconds = 40, lead = 0; std::vector<vox::Segment> seg; double detuneCents = 0; bool drums = true; unsigned seed = 1; double melody = 0.05; };
inline std::vector<float> beat (const BeatSpec& s)
{
    std::vector<float> out ((size_t) (s.seconds * s.sr), 0.0f);
    std::mt19937 rng (s.seed);  std::uniform_real_distribution<double> u (-1, 1);
    const double q = 60 / s.bpm, det = s.detuneCents / 100;
    double total = 0; for (auto& g : s.seg) total += g.beats;
    double lp = 0;
    std::vector<double> ph (24, 0.0);
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = (double) i / s.sr - s.lead;
        if (t < 0) { out[i] = 0; continue; }
        const double b = t / q;  double m = std::fmod (b, total);  size_t k = 0;
        while (k + 1 < s.seg.size() && m >= s.seg[k].beats) { m -= s.seg[k].beats; ++k; }
        std::array<int, 4> n {};  const int c = vox::voicing (s.seg[k].chord, n);
        double v = 0;
        // acorde: tres armónicos por nota, una octava por encima del bajo
        for (int j = 0; j < c; ++j) { const double f = hz (n[(size_t) j] + 12 + det); const double a = 0.055 * (0.75 + 0.25 * std::exp (-std::fmod (b, 1.0) * 2)); ph[(size_t) j] += f / s.sr; for (int h = 1; h <= 5; ++h) v += a / h * std::sin (tau * h * ph[(size_t) j]); }
        { const double f = hz (n[0] - 12 + det), e = std::exp (-std::fmod (b, 1.0) * 1.5); ph[5] += f / s.sr; v += 0.20 * e * (std::sin (tau * ph[5]) + 0.3 * std::sin (tau * 2 * ph[5])); }
        // melodía: notas del acorde y alguna de paso
        { const int step = (int) (b * 2); const int note = n[(size_t) ((step * 7) % c)] + 24 + ((step % 5) == 3 ? 2 : 0); ph[6] += hz (note + det) / s.sr; v += s.melody * std::sin (tau * ph[6]) * std::exp (-std::fmod (b * 2, 1.0) * 2); }
        if (s.drums)
        {
            const double bt = std::fmod (b, 1.0) * q, bar = std::fmod (b, 4.0);
            v += 0.55 * std::sin (tau * (48 * bt + 5 * (1 - std::exp (-bt * 35)))) * std::exp (-bt * 9);
            const double w = u (rng);  lp += 0.35 * (w - lp);
            if (bar >= 1 && bar < 2) v += 0.35 * lp * std::exp (-(bar - 1) * q * 18);
            if (bar >= 3) v += 0.35 * lp * std::exp (-(bar - 3) * q * 18);
            v += 0.06 * (w - lp) * std::exp (-std::fmod (b * 2, 1.0) * q * 0.5 * 50);
        }
        out[i] = (float) (0.7 * v);
    }
    return out;
}

/** Voz: pulsos glotales por tres formantes, melodía dada en notas MIDI (0.5 s cada una) y una "s" entre notas. */
inline std::vector<float> voice (double sr, double seconds, const std::vector<double>& melody, bool consonants = true, float amp = 0.25f)
{
    static constexpr double vowel[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
    std::vector<float> out ((size_t) (seconds * sr));
    double ph = 0, s1[3] {}, s2[3] {}, f[3] { 700, 1100, 2500 }, tilt = 0, hp = 0;
    std::mt19937 rng (3);  std::uniform_real_distribution<double> u (-1, 1);
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = (double) i / sr, pos = t / 0.5;  const size_t k = (size_t) pos;  const double in = (pos - (double) k) * 0.5;
        const double note = melody[k % melody.size()] + 0.25 * std::sin (tau * 5.2 * t) * std::min (1.0, in * 6);
        ph += hz (note) / sr;  if (ph >= 1) ph -= 1;
        const double pulse = ph < 0.45 ? ph * ph * (0.45 - ph) * 30 - 0.15 : -0.15;  tilt += 0.4 * (pulse - tilt);
        const bool ess = consonants && in > 0.40;
        double x = ess ? 0 : (pulse - 0.6 * tilt) * std::min (1.0, in * 60) * std::min (1.0, std::max (0.0, 0.40 - in) * 60 + (consonants ? 0 : 1));
        double y = 0;
        for (int b = 0; b < 3; ++b)
        {
            f[b] += (12.0 / sr) * (vowel[k % 5][b] - f[b]);
            const double g = std::tan (3.14159265 * f[b] / sr), kk = 0.12, a1 = 1 / (1 + g * (g + kk)), v3 = x - s2[b], v1 = a1 * s1[b] + g * a1 * v3, v2 = s2[b] + g * a1 * s1[b] + g * g * a1 * v3;
            s1[b] = 2 * v1 - s1[b];  s2[b] = 2 * v2 - s2[b];  y += v1 * kk * (b == 0 ? 6 : b == 1 ? 4 : 2.4);
        }
        const double w = u (rng);  hp += 0.5 * (w - hp);
        out[i] = (float) (amp * (y + (ess ? 0.35 * (w - hp) * std::sin (3.14159 * (in - 0.40) / 0.10) : 0.0)));
    }
    return out;
}
} // namespace signals
