#include "ChordAnalyzer.h"
#include "Fft.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace vox
{
namespace
{
using Chroma = std::array<float, 12>;
constexpr int kStates = 12 * kQualities;
constexpr double pi = 3.14159265358979323846;

Chord stateChord (int s) noexcept { return { (int8_t) (s / kQualities), (Quality) (s % kQualities) }; }

/** Baja a 22.05 kHz con un seno enventanado de 24 lóbulos (sin alias que ensucie el chroma). */
std::vector<float> resample (const float* x, size_t n, double from, double to)
{
    if (std::abs (from - to) < 1.0) return { x, x + n };
    const double ratio = from / to, cut = std::min (1.0, to / from) * 0.92;
    const int half = (int) std::ceil (12.0 / cut);
    constexpr int phases = 64;
    std::vector<float> table ((size_t) (phases * 2 * half));
    for (int p = 0; p < phases; ++p)
        for (int k = 0; k < 2 * half; ++k)
        {
            const double t = k - half + 1 - (double) p / phases, w = 0.5 + 0.5 * std::cos (pi * std::clamp (t / half, -1.0, 1.0));
            table[(size_t) (p * 2 * half + k)] = (float) ((std::abs (t) < 1e-9 ? cut : std::sin (pi * cut * t) / (pi * t)) * w);
        }
    std::vector<float> out ((size_t) ((double) n / ratio));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double pos = (double) i * ratio;
        const auto base = (int64_t) pos;
        const float* h = &table[(size_t) ((int) ((pos - (double) base) * phases) * 2 * half)];
        float s = 0;
        for (int k = 0; k < 2 * half; ++k) { const int64_t j = base + k - half + 1; if (j >= 0 && j < (int64_t) n) s += x[j] * h[k]; }
        out[i] = s;
    }
    return out;
}

//============================================================================== Ritmo
struct Onsets { std::vector<float> all, low; double fps = 0; };
Onsets onsetEnvelope (const std::vector<float>& x)
{
    constexpr int order = 10, N = 1 << order, hop = 220;
    Fft fft (order);
    std::vector<std::complex<float>> f ((size_t) N);
    constexpr int bands = 30;
    std::array<float, bands> last {};
    Onsets o;  o.fps = ChordAnalyzer::rate / hop;
    std::array<int, bands + 1> edge {};
    for (int b = 0; b <= bands; ++b) edge[(size_t) b] = std::clamp ((int) std::round (1.5 * std::pow ((N / 2 - 1) / 1.5, (double) b / bands)), 1, N / 2 - 1);
    for (int b = 1; b <= bands; ++b) edge[(size_t) b] = std::max (edge[(size_t) b], edge[(size_t) b - 1] + 1);
    for (size_t p = 0; p + N < x.size(); p += hop)
    {
        for (int i = 0; i < N; ++i) f[(size_t) i] = x[p + (size_t) i] * (float) (0.5 - 0.5 * std::cos (2 * pi * i / N));
        fft.transform (f.data());
        float flux = 0, low = 0;
        for (int b = 0; b < bands; ++b)
        {
            float e = 0;
            const int hi = std::min (edge[(size_t) b + 1], N / 2);
            for (int k = edge[(size_t) b]; k < hi; ++k) e += std::norm (f[(size_t) k]);
            const float l = std::log1p (2000.0f * e / (float) (N * N) * 40.0f), d = std::max (0.0f, l - last[(size_t) b]);
            flux += d;  if (hi * ChordAnalyzer::rate / N < 180.0) low += d;
            last[(size_t) b] = l;
        }
        o.all.push_back (flux);  o.low.push_back (low);
    }
    // resta la media local: solo quedan los golpes
    for (auto* v : { &o.all, &o.low })
    {
        std::vector<float> c (*v);
        const int w = (int) (0.35 * o.fps);
        double sum = 0; int n = 0;
        for (int i = 0; i < (int) c.size() + w; ++i)
        {
            if (i < (int) c.size()) { sum += c[(size_t) i]; ++n; }
            if (i - 2 * w - 1 >= 0) { sum -= c[(size_t) (i - 2 * w - 1)]; --n; }
            if (const int k = i - w; k >= 0 && k < (int) c.size()) (*v)[(size_t) k] = std::max (0.0f, c[(size_t) k] - (float) (sum / std::max (1, n)));
        }
    }
    return o;
}

float interp (const std::vector<float>& v, double p) noexcept
{
    if (p < 0 || p + 1 >= (double) v.size()) return 0;
    const auto i = (size_t) p;  const float u = (float) (p - (double) i);
    return v[i] + u * (v[i + 1] - v[i]);
}

double estimateTempo (const Onsets& o)
{
    const int maxLag = std::min ((int) o.all.size() - 1, (int) (o.fps * 60.0 / ChordAnalyzer::minBpm * 16.5));
    if (maxLag < 40) return 0;
    std::vector<float> ac ((size_t) maxLag + 1);
    double energy = 1e-9;
    for (float v : o.all) energy += (double) v * v;
    for (int l = 1; l <= maxLag; ++l)
    {
        double s = 0;
        for (size_t i = (size_t) l; i < o.all.size(); ++i) s += (double) o.all[i] * o.all[i - (size_t) l];
        ac[(size_t) l] = (float) (s / energy * (double) o.all.size() / (double) (o.all.size() - (size_t) l));
    }
    auto comb = [&] (double bpm)
    {
        const double lag = o.fps * 60.0 / bpm;
        double s = 0, w = 0;
        for (int k : { 1, 2, 3, 4, 8, 16 }) if (lag * k < maxLag) { const double g = k == 3 ? 0.35 : k == 1 ? 1.2 : 1.0; s += g * interp (ac, lag * k); w += g; }
        s += 0.35 * interp (ac, lag * 0.5);  w += 0.35;                       // corcheas
        return s / w;
    };
    double best = 0, bestScore = -1;
    for (double b = ChordAnalyzer::minBpm; b <= ChordAnalyzer::maxBpm; b += 0.25)
    {
        const double oct = std::log2 (b / 112.0), score = comb (b) * std::exp (-0.5 * oct * oct / (0.75 * 0.75));
        if (score > bestScore) { bestScore = score; best = b; }
    }
    // afina con los retardos largos: ahí un error de tempo se acumula y se nota
    auto fine = [&] (double b) { const double lag = o.fps * 60.0 / b; double s = 0; for (int k : { 4, 8, 12, 16 }) if (lag * k < maxLag) s += k * interp (ac, lag * k); return s; };
    double refined = best, top = -1;
    for (double b = best - 1.2; b <= best + 1.2; b += 0.01) if (const double s = fine (b); s > top) { top = s; refined = b; }
    if (std::abs (refined - std::round (refined)) < 0.12) refined = std::round (refined);   // casi todos los beats se hacen a un BPM entero
    return refined;
}

double pulse (const Onsets& o, double period, double phase)
{
    double s = 0;
    for (double p = phase; p < (double) o.all.size(); p += period) s += interp (o.all, p) + 1.5 * interp (o.low, p);
    return s;
}
double beatPhase (const Onsets& o, double period, double from, double to, double& score)
{
    double best = from;  score = -1;
    for (double ph = from; ph < to; ph += 0.25) if (const double s = pulse (o, period, ph); s > score) { score = s; best = ph; }
    return best;
}

//============================================================================== Armonía
struct Spectrogram { std::vector<Chroma> chroma, bass; double fps = 0; };
Spectrogram chromagram (const std::vector<float>& x, const AnalysisInput& in)
{
    constexpr int order = 13, N = 1 << order, hop = 1024;
    Fft fft (order);
    std::vector<std::complex<float>> f ((size_t) N);
    std::vector<float> window ((size_t) N), mag ((size_t) N / 2);
    for (int i = 0; i < N; ++i) window[(size_t) i] = (float) (0.42 - 0.5 * std::cos (2 * pi * i / N) + 0.08 * std::cos (4 * pi * i / N));
    struct Peak { float hz, a; };
    std::vector<std::vector<Peak>> frames;
    const double hz = ChordAnalyzer::rate / N;
    double tx = 0, ty = 0;
    // El compás se centra en su ventana: se rellena medio marco al principio
    for (int64_t p = -N / 2; p + N / 2 < (int64_t) x.size(); p += hop)
    {
        if (in.cancel != nullptr && in.cancel->load()) return {};
        if (in.progress != nullptr) in.progress->store (0.35f + 0.55f * (float) std::max<int64_t> (0, p) / (float) x.size());
        for (int i = 0; i < N; ++i) { const int64_t j = p + i; f[(size_t) i] = j >= 0 && j < (int64_t) x.size() ? x[(size_t) j] * window[(size_t) i] : 0.0f; }
        fft.transform (f.data());
        for (int k = 0; k < N / 2; ++k) mag[(size_t) k] = std::abs (f[(size_t) k]);
        std::vector<Peak> peaks;
        const int k0 = (int) (52 / hz), k1 = (int) (2100 / hz);
        // suelo local: un pico solo cuenta si sobresale de sus vecinos (así la batería casi no aporta)
        for (int k = k0; k < k1; ++k)
        {
            const float m = mag[(size_t) k];
            if (m <= mag[(size_t) k - 1] || m < mag[(size_t) k + 1]) continue;
            const int r = std::max (6, k / 14);
            float floorMag = 0;  int c = 0;
            for (int j = std::max (1, k - r); j <= std::min (N / 2 - 1, k + r); ++j) if (std::abs (j - k) > 3) { floorMag += mag[(size_t) j]; ++c; }
            floorMag /= (float) std::max (1, c);
            if (m < 2.2f * floorMag) continue;
            const float a = std::log (mag[(size_t) k - 1] + 1e-9f), b = std::log (m + 1e-9f), d = std::log (mag[(size_t) k + 1] + 1e-9f);
            const float off = 0.5f * (a - d) / (a - 2 * b + d - 1e-9f);
            const float freq = (float) ((k + off) * hz), amp = m - floorMag;
            peaks.push_back ({ freq, amp });
            if (freq > 200) { const double st = 12.0 * std::log2 (freq / 440.0), dv = st - std::round (st); const double w = std::sqrt (amp); tx += w * std::cos (2 * pi * dv); ty += w * std::sin (2 * pi * dv); }
        }
        frames.push_back (std::move (peaks));
    }
    const double tuning = std::atan2 (ty, tx) / (2 * pi);          // en semitonos: temas afinados a 432 Hz o acelerados
    Spectrogram s;  s.fps = ChordAnalyzer::rate / hop;
    for (const auto& peaks : frames)
    {
        Chroma c {}, b {};
        for (const auto& p : peaks)
        {
            const double st = 69.0 + 12.0 * std::log2 (p.hz / 440.0) - tuning, n = std::round (st), d = st - n;
            const float near = (float) std::exp (-0.5 * d * d / (0.16 * 0.16)), a = std::pow (p.a, 0.55f) * near;
            const int pc = ((int) n % 12 + 12) % 12;
            // los agudos pesan menos: ahí mandan los armónicos, no las notas
            const double oct = std::log2 (p.hz / 330.0);
            c[(size_t) pc] += a * (float) std::exp (-0.5 * oct * oct / (1.15 * 1.15));
            if (p.hz < 262) b[(size_t) pc] += a * (p.hz < 131 ? 1.0f : 0.55f);
        }
        s.chroma.push_back (c);  s.bass.push_back (b);
    }
    return s;
}

/** Perfil de cada acorde: las notas propias más los armónicos que cada una deja caer sobre otras notas. */
const std::array<Chroma, kStates>& templates()
{
    static const auto t = []
    {
        std::array<Chroma, kStates> r {};
        for (int s = 0; s < kStates; ++s)
        {
            const auto c = stateChord (s);
            const auto iv = c.intervals();
            const float weight[] { 1.0f, 0.95f, 0.9f, 0.85f };
            for (int i = 0; i < 4; ++i)
                if (iv[(size_t) i] >= 0)
                {
                    const int pc = c.root + iv[(size_t) i];
                    r[(size_t) s][(size_t) (pc % 12)] += weight[i];
                    r[(size_t) s][(size_t) ((pc + 7) % 12)] += 0.16f * weight[i];    // 3.er armónico
                    r[(size_t) s][(size_t) ((pc + 4) % 12)] += 0.07f * weight[i];    // 5.º armónico
                }
            float n = 0; for (float v : r[(size_t) s]) n += v * v;
            for (auto& v : r[(size_t) s]) v /= std::sqrt (n);
        }
        return r;
    }();
    return t;
}
void normalise (Chroma& c) noexcept { float n = 1e-9f; for (float v : c) n += v * v; n = 1.0f / std::sqrt (n); for (auto& v : c) v *= n; }

float chordScore (int s, const Chroma& c, const Chroma& b) noexcept
{
    float dot = 0;
    for (size_t i = 0; i < 12; ++i) dot += c[i] * templates()[(size_t) s][i];
    const auto ch = stateChord (s);
    const float fifth = b[(size_t) ((ch.root + 7) % 12)];
    float v = dot + 0.17f * b[(size_t) ch.root] + 0.03f * fifth;
    if ((int) ch.quality >= 2) v -= 0.012f;                       // a igualdad, la tríada
    return v;
}
bool diatonic (const Chord& c, int root, bool minor) noexcept
{
    static constexpr bool majorScale[] { 1,0,1,0,1,1,0,1,0,1,0,1 }, minorScale[] { 1,0,1,1,0,1,0,1,1,0,1,1 };   // menor natural + sensible
    const bool* scale = minor ? minorScale : majorScale;
    for (int i : c.intervals()) if (i >= 0 && ! scale[((c.root + i - root) % 12 + 12) % 12]) return false;
    return true;
}
} // namespace

//==============================================================================
Chord ChordAnalyzer::matchTemplate (const Chroma& chroma, const Chroma& bass, float* score) noexcept
{
    Chroma c = chroma, b = bass;  normalise (c);  normalise (b);
    int best = 0; float top = -1;
    for (int s = 0; s < kStates; ++s) if (const float v = chordScore (s, c, b); v > top) { top = v; best = s; }
    if (score != nullptr) *score = top;
    return stateChord (best);
}

void ChordAnalyzer::estimateKey (const Chroma& chroma, int& root, bool& minor) noexcept
{
    static constexpr float maj[] { 5.0f,2.0f,3.5f,2.0f,4.5f,4.0f,2.0f,4.5f,2.0f,3.5f,1.5f,4.0f }, min[] { 5.0f,2.0f,3.5f,4.5f,2.0f,4.0f,2.0f,4.5f,3.5f,2.0f,2.8f,2.8f };
    float best = -9;
    const float mean = std::accumulate (chroma.begin(), chroma.end(), 0.0f) / 12.0f;
    for (int m = 0; m < 2; ++m)
    {
        const float* p = m ? min : maj;
        float pm = 0; for (int i = 0; i < 12; ++i) pm += p[i] / 12.0f;
        for (int r = 0; r < 12; ++r)
        {
            float a = 0, b = 1e-9f, c = 1e-9f;
            for (int i = 0; i < 12; ++i) { const float x = chroma[(size_t) ((r + i) % 12)] - mean, y = p[i] - pm; a += x * y; b += x * x; c += y * y; }
            if (const float v = a / std::sqrt (b * c); v > best) { best = v; root = r; minor = m == 1; }
        }
    }
}

AnalysisResult ChordAnalyzer::analyse (const AnalysisInput& in) const
{
    AnalysisResult out;
    auto stop = [&] { return in.cancel != nullptr && in.cancel->load(); };
    auto tell = [&] (float v) { if (in.progress != nullptr) in.progress->store (v); };
    if (in.mono == nullptr || in.length < (size_t) (in.sampleRate * 2.0)) return out;
    tell (0.02f);
    auto x = resample (in.mono, in.length, in.sampleRate, rate);
    if (stop()) return out;
    double power = 0; for (float v : x) power += (double) v * v;
    if (power / (double) x.size() < 1e-9) return out;             // silencio
    tell (0.15f);

    // 1) Tempo y pulsos
    auto onsets = onsetEnvelope (x);
    if (stop() || onsets.all.size() < 64) return out;
    tell (0.28f);
    double bpm = in.knownBpm, first = in.firstBeat;
    const bool grid = bpm > 0;
    if (! grid) bpm = estimateTempo (onsets);
    if (bpm <= 0) return out;
    // Un bucle exportado (4, 8, 16 compases justos) empieza en el primer golpe y se repite: se analiza dando dos vueltas
    bool loopFile = false, fromStart = false;
    double opening = 0;  const size_t few = std::min (x.size(), (size_t) (0.12 * rate));  for (size_t i = 0; i < few; ++i) opening += (double) x[i] * x[i];
    const bool sounds = opening / (double) few > 0.05 * power / (double) x.size();
    if (const double length = (double) x.size() / rate; ! grid && sounds && length < 60)
        for (const double b : { std::round (bpm), bpm })
        {
            const double bars = std::round (length * b / 240.0), exact = bars * 240.0 / b;
            if (bars < 2 || ((int) bars % 4 != 0 && bars != 2) || std::abs (length - exact) > 0.08) continue;
            loopFile = true;  bpm = b;
            const auto lap = (size_t) std::llround (exact * rate);
            x.resize (lap, 0.0f);  x.resize (lap * 2);  std::copy_n (x.begin(), lap, x.begin() + (std::ptrdiff_t) lap);
            onsets = onsetEnvelope (x);
            break;
        }
    const double beat = 60.0 / bpm, duration = (double) x.size() / rate;
    if (! grid)
    {
        const double period = beat * onsets.fps, lead = 512.0 / rate * onsets.fps;       // el centro de la ventana va medio marco por delante
        double top = 0, start = 0;
        const double anywhere = beatPhase (onsets, period, 0, period, top), atStart = beatPhase (onsets, period, period - lead, period - lead + 0.06 * onsets.fps, start);
        loopFile = loopFile && start > 0.6 * top * (1.0 - 1.0 / std::max (2.0, duration / beat));
        // Aunque no sea un bucle justo (cola de reverb), un archivo que arranca sonando casi siempre arranca en el primer pulso
        fromStart = loopFile || (start > 0.78 * top && sounds);
        first = ((fromStart ? atStart - period : anywhere) + lead) / onsets.fps;
    }
    first = std::fmod (first, beat * (grid ? 4 : 1));
    if (! grid && ! fromStart && first - beat > -0.09) first -= beat;            // un tema que arranca justo en el primer golpe no pierde ese pulso
    tell (0.34f);

    // 2) Chroma por pulso
    const auto sp = chromagram (x, in);
    if (stop() || sp.chroma.empty()) return out;
    int beats = (int) ((duration - first) / beat + 0.15);
    if (beats < 4) return out;
    std::vector<Chroma> cb, bb;
    std::vector<float> loud;
    auto perBeat = [&]
    {
    cb.assign ((size_t) beats, {});  bb.assign ((size_t) beats, {});  loud.assign ((size_t) beats, 0.0f);  out.chroma = {};
    for (int i = 0; i < beats; ++i)
    {
        const int a = std::max (0, (int) std::ceil ((first + (i + 0.12) * beat) * sp.fps)), b = std::min ((int) sp.chroma.size() - 1, (int) ((first + (i + 0.97) * beat) * sp.fps));
        for (int k = a; k <= std::max (a, b) && k < (int) sp.chroma.size(); ++k) for (size_t p = 0; p < 12; ++p) { cb[(size_t) i][p] += sp.chroma[(size_t) k][p]; bb[(size_t) i][p] += sp.bass[(size_t) k][p]; }
        for (float v : cb[(size_t) i]) loud[(size_t) i] += v;
        for (size_t p = 0; p < 12; ++p) out.chroma[p] += cb[(size_t) i][p];
        normalise (cb[(size_t) i]);  normalise (bb[(size_t) i]);
    }
    };
    if (! grid && ! fromStart)
    {   // Con el bombo en cada corchea (150-180 BPM leídos a la mitad) el pulso puede caer a contratiempo: gana la fase con pulsos de un solo acorde
        auto purity = [&] { perBeat(); float t = 0; for (int i = 0; i < beats; ++i) { float m = 0; for (int s = 0; s < kStates; ++s) m = std::max (m, chordScore (s, cb[(size_t) i], bb[(size_t) i])); t += m; } return t / (float) beats; };
        const double was = first;  const int count = beats;
        const float here = purity();
        first = was + (was >= 0.5 * beat ? -0.5 : 0.5) * beat;  beats = (int) ((duration - first) / beat + 0.15);
        if (beats < 4 || purity() < here + 0.008f) { first = was;  beats = count; }
    }
    perBeat();
    int keyRoot = 0; bool keyMinor = true;
    estimateKey (out.chroma, keyRoot, keyMinor);

    // 3) Acordes: Viterbi. Cambiar cuesta, y cuesta menos en el inicio de un compás; dos pasadas con la tonalidad ya corregida.
    std::vector<int> path ((size_t) beats);
    int downbeat = 0;
    float confidence = 0;
    auto viterbi = [&] (int bar)
    {
        std::vector<std::array<float, kStates>> v ((size_t) beats);
        std::vector<std::array<int16_t, kStates>> from ((size_t) beats);
        std::array<float, kStates> prior {};
        for (int s = 0; s < kStates; ++s) prior[(size_t) s] = diatonic (stateChord (s), keyRoot, keyMinor) ? 0.045f : 0.0f;
        for (int i = 0; i < beats; ++i)
        {
            int top = 0; if (i > 0) for (int s = 1; s < kStates; ++s) if (v[(size_t) i - 1][(size_t) s] > v[(size_t) i - 1][(size_t) top]) top = s;
            const int m = ((i - bar) % 4 + 4) % 4;
            const float change = m == 0 ? 0.10f : m == 2 ? 0.18f : 0.42f;
            for (int s = 0; s < kStates; ++s)
            {
                const float e = chordScore (s, cb[(size_t) i], bb[(size_t) i]) + prior[(size_t) s];
                if (i == 0) { v[0][(size_t) s] = e; continue; }
                const float stay = v[(size_t) i - 1][(size_t) s], jump = v[(size_t) i - 1][(size_t) top] - change;
                v[(size_t) i][(size_t) s] = e + std::max (stay, jump);
                from[(size_t) i][(size_t) s] = (int16_t) (stay >= jump ? s : top);
            }
        }
        int s = (int) (std::max_element (v.back().begin(), v.back().end()) - v.back().begin());
        const float total = v.back()[(size_t) s];
        for (int i = beats - 1; i >= 0; --i) { path[(size_t) i] = s; if (i > 0) s = from[(size_t) i][(size_t) s]; }
        return total;
    };
    // El compás empieza donde los cambios de acorde salen más baratos; los golpes graves desempatan
    if (! grid)
    {
        std::array<float, 4> kick {};
        for (int i = 0; i < beats; ++i) kick[(size_t) (i % 4)] += interp (onsets.low, (first + i * beat - 512.0 / rate) * onsets.fps);
        const float kt = kick[0] + kick[1] + kick[2] + kick[3] + 1e-6f;
        float best = -1e9f;
        for (int b = 0; b < 4; ++b) if (const float s = viterbi (b) + 0.6f * kick[(size_t) b] / kt + (b != 0 ? 0.0f : loopFile ? 0.6f : fromStart ? 0.2f : 0.0f); s > best) { best = s; downbeat = b; }
    }
    for (int pass = 0; pass < 2; ++pass)
    {
        const float total = viterbi (downbeat);
        confidence = std::clamp ((total / (float) beats - 0.80f) / 0.26f, 0.0f, 1.0f);
        // la tonalidad se vuelve a votar con los acordes encontrados: el primero y los de tónica pesan más
        Chroma votes {};
        for (int i = 0; i < beats; ++i) { const auto c = stateChord (path[(size_t) i]); for (int q : c.intervals()) if (q >= 0) votes[(size_t) ((c.root + q) % 12)] += q == 0 ? 1.3f : 1.0f; }
        Chroma mix = out.chroma;  normalise (mix);  normalise (votes);
        for (size_t p = 0; p < 12; ++p) mix[p] = 0.4f * mix[p] + 0.6f * votes[p] + (p == (size_t) stateChord (path[(size_t) std::min (downbeat, beats - 1)]).root ? 0.05f : 0.0f);
        estimateKey (mix, keyRoot, keyMinor);
    }
    out.perBeat.resize ((size_t) beats);
    for (int i = 0; i < beats; ++i) out.perBeat[(size_t) i] = stateChord (path[(size_t) i]);
    tell (0.93f);

    // 4) Bucle: el periodo más corto (en compases) que repite los acordes; cada pulso se decide por votación entre las repeticiones
    const int bars = std::max (1, (beats - downbeat) / 4);
    auto at = [&] (int bar, int q) { return path[(size_t) (downbeat + bar * 4 + q)]; };
    int period = std::min (bars, 8);  float bestP = -1;
    for (int p : { 1, 2, 4, 8 })
    {
        if (p > bars) break;
        int same = 0, all = 0;
        for (int b = p; b < bars; ++b) for (int q = 0; q < 4; ++q) { if (loud[(size_t) (downbeat + b * 4 + q)] < 1e-4f) continue; same += at (b, q) == at (b - p, q); ++all; }
        const float agree = all > 0 ? (float) same / (float) all : (p == std::min (bars, 8) ? 1.0f : 0.0f), score = agree - 0.02f * std::log2 ((float) p);
        if (score > bestP + 0.04f) { bestP = score; period = p; }
    }
    if (bestP < 0.70f) period = std::min (bars, 8);               // nada se repite todavía: se muestra todo lo oído
    std::vector<int> loop;
    for (int q = 0; q < period * 4; ++q)
    {
        std::map<int, float> vote;
        for (int b = q / 4; b < bars; b += period) vote[at (b, q % 4)] += 0.2f + loud[(size_t) (downbeat + b * 4 + q % 4)];
        loop.push_back (std::max_element (vote.begin(), vote.end(), [] (auto& a, auto& b) { return a.second < b.second; })->first);
    }
    // Mayor y su relativa menor comparten notas. Decide lo que decide un músico: dónde empieza la vuelta, cuánto dura la tónica y si hay dominante
    {
        auto weigh = [&] (int root, bool minor)
        {
            float t = 0, v = 0;
            for (int s : loop) { const auto c = stateChord (s); const bool m = c.quality == Quality::minor || c.quality == Quality::min7; if (c.root == root && m == minor) t += 1; if (c.root == (root + 7) % 12 && ! m) v = 1; }
            const auto f = stateChord (loop.front());  const bool fm = f.quality == Quality::minor || f.quality == Quality::min7;
            return t / (float) loop.size() + (f.root == root && fm == minor && f.quality != Quality::dom7 ? 0.5f : 0.0f) + 0.35f * v;
        };
        const int other = keyMinor ? (keyRoot + 3) % 12 : (keyRoot + 9) % 12;
        if (weigh (other, ! keyMinor) > weigh (keyRoot, keyMinor) + 0.02f) { keyRoot = other; keyMinor = ! keyMinor; }
    }
    auto& p = out.progression;
    p = {};
    for (int q = 0; q < (int) loop.size(); ++q)
    {
        const bool newBar = q % 4 == 0;                            // un acorde que dura más de un compás se muestra compás a compás
        if (q > 0 && loop[(size_t) q] == loop[(size_t) q - 1] && ! (newBar && period <= 4)) { p.seg[(size_t) p.count - 1].beats += 1; continue; }
        if (p.count == kMaxSegments) break;
        p.seg[(size_t) p.count++] = { stateChord (loop[(size_t) q]), 1 };
    }
    p.keyRoot = (int8_t) keyRoot;  p.keyMinor = keyMinor;  p.bpm = (float) bpm;  p.confidence = confidence;
    out.firstDownbeat = first + downbeat * beat;
    out.ok = p.count > 0;
    tell (1.0f);
    return out;
}
} // namespace vox
